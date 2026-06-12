#include "DatabaseManager.h"
#include <sstream>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <direct.h>  // _mkdir

DatabaseManager::DatabaseManager()
    : hEnv(SQL_NULL_HANDLE), hDbc(SQL_NULL_HANDLE), connected(false) {
}

DatabaseManager::~DatabaseManager() {
    disconnect();
}

// ----------------------------------------------------------------
// 인코딩 변환 유틸리티
// ----------------------------------------------------------------

std::wstring DatabaseManager::toWide(const std::string& utf8) {
    if (utf8.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    if (size <= 0) return L"";
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &result[0], size);
    return result;
}

std::string DatabaseManager::toUtf8(const std::wstring& wide) {
    if (wide.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return "";
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &result[0], size, nullptr, nullptr);
    return result;
}

// ----------------------------------------------------------------
// ODBC 오류 수집
// ----------------------------------------------------------------

void DatabaseManager::collectError(SQLSMALLINT handleType, SQLHANDLE handle) {
    SQLWCHAR state[8] = {};
    SQLWCHAR msg[SQL_MAX_MESSAGE_LENGTH] = {};
    SQLINTEGER nativeErr = 0;
    SQLSMALLINT msgLen = 0;
    lastError.clear();

    SQLSMALLINT i = 1;
    SQLRETURN ret;
    while ((ret = SQLGetDiagRecW(handleType, handle, i++,
        state, &nativeErr, msg, SQL_MAX_MESSAGE_LENGTH, &msgLen)) == SQL_SUCCESS)
    {
        if (!lastError.empty()) lastError += "\n";
        lastError += "[" + toUtf8(state) + "] " + toUtf8(std::wstring(msg, msgLen));
    }
}

// ----------------------------------------------------------------
// 연결 / 해제
// ----------------------------------------------------------------

bool DatabaseManager::connect(const std::string& connStr) {
    if (dbType == DbType::LOCAL_FILE) {
        return connectLocalFile(connStr);
    }

    SQLRETURN ret;

    ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv);
    if (!SQL_SUCCEEDED(ret)) {
        lastError = "환경 핸들 생성 실패";
        return false;
    }

    ret = SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        collectError(SQL_HANDLE_ENV, hEnv);
        return false;
    }

    ret = SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc);
    if (!SQL_SUCCEEDED(ret)) {
        lastError = "연결 핸들 생성 실패";
        return false;
    }

    std::wstring wConn = toWide(connStr);
    SQLWCHAR outStr[2048] = {};
    SQLSMALLINT outLen = 0;

    ret = SQLDriverConnectW(
        hDbc,
        NULL,
        (SQLWCHAR*)wConn.c_str(),
        (SQLSMALLINT)wConn.size(),
        outStr, 2048, &outLen,
        SQL_DRIVER_NOPROMPT
    );

    if (!SQL_SUCCEEDED(ret)) {
        collectError(SQL_HANDLE_DBC, hDbc);
        SQLFreeHandle(SQL_HANDLE_DBC, hDbc);
        SQLFreeHandle(SQL_HANDLE_ENV, hEnv);
        hDbc = SQL_NULL_HANDLE;
        hEnv = SQL_NULL_HANDLE;
        return false;
    }

    // 자동 커밋 활성화
    SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);

    connected = true;
    return true;
}

void DatabaseManager::disconnect() {
    if (dbType == DbType::LOCAL_FILE) {
        connected = false;
        localDbPath.clear();
        return;
    }
    if (connected && hDbc != SQL_NULL_HANDLE) {
        SQLDisconnect(hDbc);
        connected = false;
    }
    if (hDbc != SQL_NULL_HANDLE) {
        SQLFreeHandle(SQL_HANDLE_DBC, hDbc);
        hDbc = SQL_NULL_HANDLE;
    }
    if (hEnv != SQL_NULL_HANDLE) {
        SQLFreeHandle(SQL_HANDLE_ENV, hEnv);
        hEnv = SQL_NULL_HANDLE;
    }
}

// ----------------------------------------------------------------
// SQL 실행
// ----------------------------------------------------------------

bool DatabaseManager::executeSQL(const std::string& sql) {
    if (!connected) {
        lastError = "DB에 연결되어 있지 않습니다.";
        return false;
    }
    // LOCAL_FILE 모드는 SQL 미사용
    if (dbType == DbType::LOCAL_FILE) return true;

    SQLHSTMT hStmt = SQL_NULL_HANDLE;
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

    std::wstring wSql = toWide(sql);
    SQLRETURN ret = SQLExecDirectW(hStmt, (SQLWCHAR*)wSql.c_str(), (SQLINTEGER)wSql.size());

    bool ok = SQL_SUCCEEDED(ret) || ret == SQL_NO_DATA;
    if (!ok) {
        collectError(SQL_HANDLE_STMT, hStmt);
    }

    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    return ok;
}

// ----------------------------------------------------------------
// DB 타입별 SQL 컬럼 타입
// ----------------------------------------------------------------

std::string DatabaseManager::getSqlType(const ColumnDef& col) const {
    if (dbType == DbType::SQLITE) {
        switch (col.type) {
        case ColumnType::INT_TYPE:
        case ColumnType::BOOL_TYPE:  return "INTEGER";
        case ColumnType::FLOAT_TYPE: return "REAL";
        default:                     return "TEXT";
        }
    }
    // SQL Server / GENERIC
    switch (col.type) {
    case ColumnType::INT_TYPE:     return "INT";
    case ColumnType::FLOAT_TYPE:   return "FLOAT";
    case ColumnType::BOOL_TYPE:    return "BIT";
    case ColumnType::DATE_TYPE:    return "DATE";
    case ColumnType::VARCHAR_TYPE:
        return "NVARCHAR(" + std::to_string(col.maxLength > 0 ? col.maxLength : 255) + ")";
    default:
        return "NVARCHAR(255)";
    }
}

// ----------------------------------------------------------------
// 테이블 생성
// ----------------------------------------------------------------

bool DatabaseManager::createTable(const TableDef& table) {
    if (dbType == DbType::LOCAL_FILE) return createTableLocalFile(table);

    std::ostringstream sql;

    if (dbType == DbType::SQLSERVER) {
        // SQL Server: IF NOT EXISTS 패턴
        sql << "IF OBJECT_ID(N'" << table.tableName << "', N'U') IS NULL\n";
        sql << "BEGIN\n";
        sql << "    CREATE TABLE " << table.tableName << " (\n";
        sql << "        id INT IDENTITY(1,1) PRIMARY KEY";
        for (const auto& col : table.columns) {
            sql << ",\n        " << col.name << " " << getSqlType(col);
            if (!col.nullable) sql << " NOT NULL";
        }
        sql << "\n    )\n";
        sql << "END";
    } else {
        // SQLite / GENERIC: CREATE TABLE IF NOT EXISTS
        sql << "CREATE TABLE IF NOT EXISTS " << table.tableName << " (\n";
        if (dbType == DbType::SQLITE) {
            sql << "    id INTEGER PRIMARY KEY AUTOINCREMENT";
        } else {
            sql << "    id INTEGER PRIMARY KEY";
        }
        for (const auto& col : table.columns) {
            sql << ",\n    " << col.name << " " << getSqlType(col);
            if (!col.nullable) sql << " NOT NULL";
        }
        sql << "\n)";
    }

    return executeSQL(sql.str());
}

// ----------------------------------------------------------------
// 값 따옴표 처리
// ----------------------------------------------------------------

std::string DatabaseManager::quoteValue(const std::string& val, bool isStr) const {
    if (val == "NULL") return "NULL";
    if (!isStr) return val;

    // 단일 따옴표 이스케이프 ('' 로 치환)
    std::string escaped;
    escaped.reserve(val.size() + 4);
    for (char c : val) {
        if (c == '\'') escaped += '\'';
        escaped += c;
    }
    return "'" + escaped + "'";
}

// ----------------------------------------------------------------
// 더미 데이터 삽입
// ----------------------------------------------------------------

int DatabaseManager::insertRows(const TableDef& table, int count, DataGenerator& gen) {
    if (!connected) {
        lastError = "DB에 연결되어 있지 않습니다.";
        return -1;
    }
    if (dbType == DbType::LOCAL_FILE) return insertRowsLocalFile(table, count, gen);

    // INSERT 앞부분 (컬럼 목록) 미리 빌드
    std::string insertPrefix = "INSERT INTO " + table.tableName + " (";
    for (size_t j = 0; j < table.columns.size(); ++j) {
        if (j > 0) insertPrefix += ", ";
        insertPrefix += table.columns[j].name;
    }
    insertPrefix += ") VALUES (";

    int successCount = 0;
    for (int i = 0; i < count; ++i) {
        std::string sql = insertPrefix;
        for (size_t j = 0; j < table.columns.size(); ++j) {
            if (j > 0) sql += ", ";
            std::string val = gen.generate(table.columns[j]);
            sql += quoteValue(val, isStringType(table.columns[j].type));
        }
        sql += ")";

        if (executeSQL(sql)) {
            ++successCount;
        }

        // 10개마다 진행률 출력
        if ((i + 1) % 10 == 0 || i == count - 1) {
            printf("\r  진행: %d / %d", i + 1, count);
            fflush(stdout);
        }
    }
    printf("\n");

    return successCount;
}

// ----------------------------------------------------------------
// 로컬 파일 (CSV) 구현
// ----------------------------------------------------------------

bool DatabaseManager::connectLocalFile(const std::string& folderPath) {
    // 폴더 생성 (이미 있으면 무시)
    if (_mkdir(folderPath.c_str()) != 0 && errno != EEXIST) {
        lastError = "폴더 생성 실패: " + folderPath;
        return false;
    }
    localDbPath = folderPath;
    // 경로 끝에 구분자 보장
    if (!localDbPath.empty() &&
        localDbPath.back() != '\\' && localDbPath.back() != '/') {
        localDbPath += '\\';
    }
    connected = true;
    return true;
}

bool DatabaseManager::createTableLocalFile(const TableDef& table) {
    std::string filepath = localDbPath + table.tableName + ".csv";

    // 이미 존재하면 그대로 사용
    FILE* check = fopen(filepath.c_str(), "r");
    if (check) { fclose(check); return true; }

    // 새 파일: UTF-8 BOM + 헤더 행 작성
    FILE* f = fopen(filepath.c_str(), "wb");
    if (!f) { lastError = "파일 생성 실패: " + filepath; return false; }

    // UTF-8 BOM (Excel 한글 인식용)
    unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
    fwrite(bom, 1, 3, f);

    fprintf(f, "id");
    for (const auto& col : table.columns) {
        fprintf(f, ",%s", col.name.c_str());
    }
    fprintf(f, "\r\n");
    fclose(f);
    return true;
}

// CSV 값 이스케이프: 쉼표·따옴표·줄바꿈 포함 시 큰따옴표로 감싸기
std::string DatabaseManager::csvEscape(const std::string& val) const {
    bool needsQuote = false;
    for (char c : val) {
        if (c == ',' || c == '"' || c == '\n' || c == '\r') {
            needsQuote = true; break;
        }
    }
    if (!needsQuote) return val;

    std::string out = "\"";
    for (char c : val) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
    return out;
}

int DatabaseManager::insertRowsLocalFile(const TableDef& table, int count, DataGenerator& gen) {
    std::string filepath = localDbPath + table.tableName + ".csv";

    // 현재 행 수 파악 (ID 시작값 계산)
    int nextId = 1;
    FILE* rf = fopen(filepath.c_str(), "rb");
    if (rf) {
        char buf[4096];
        while (fgets(buf, sizeof(buf), rf)) ++nextId;
        fclose(rf);
        nextId -= 1;  // 헤더 제외
    }

    // 추가 쓰기 모드 (UTF-8)
    FILE* f = fopen(filepath.c_str(), "ab");
    if (!f) { lastError = "파일 열기 실패: " + filepath; return -1; }

    int successCount = 0;
    for (int i = 0; i < count; ++i) {
        fprintf(f, "%d", nextId + i);
        for (const auto& col : table.columns) {
            std::string val = gen.generate(col);
            fprintf(f, ",%s", csvEscape(val).c_str());
        }
        fprintf(f, "\r\n");
        ++successCount;

        if ((i + 1) % 10 == 0 || i == count - 1) {
            printf("\r  진행: %d / %d", i + 1, count);
            fflush(stdout);
        }
    }
    fclose(f);
    printf("\n");
    return successCount;
}

// ----------------------------------------------------------------
// LocalDB / SQL Server: DB 자동 생성
// master에 임시 연결 → 대상 DB 없으면 CREATE DATABASE → 임시 연결 해제
// ----------------------------------------------------------------

bool DatabaseManager::ensureDatabase(const std::string& masterConnStr, const std::string& dbName) {
    DatabaseManager temp;
    if (!temp.connect(masterConnStr)) {
        lastError = "master 연결 실패: " + temp.getLastError();
        return false;
    }

    // 이미 존재하면 그냥 성공
    std::string sql =
        "IF NOT EXISTS (SELECT name FROM sys.databases WHERE name = N'" + dbName + "') "
        "CREATE DATABASE [" + dbName + "]";

    bool ok = temp.executeSQL(sql);
    if (!ok) lastError = "DB 생성 실패: " + temp.getLastError();
    temp.disconnect();
    return ok;
}
