#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sql.h>
#include <sqlext.h>

#include <string>
#include "DataTypes.h"
#include "DataGenerator.h"

// ODBC 기반 데이터베이스 연결 및 더미 데이터 삽입 관리자
class DatabaseManager {
public:
    DatabaseManager();
    ~DatabaseManager();

    // DB 연결 (ODBC 연결 문자열)
    bool connect(const std::string& connStr);

    // DB 연결 해제
    void disconnect();

    // 연결 상태 확인
    bool isConnected() const { return connected; }

    // DB 타입 설정 (SQL 생성 방식 결정)
    void setDbType(DbType type) { dbType = type; }

    // SQL 실행 (DDL / DML)
    bool executeSQL(const std::string& sql);

    // 테이블 생성 (DB 타입에 따라 SQL 자동 생성)
    bool createTable(const TableDef& table);

    // 더미 데이터 생성 후 삽입, 성공한 행 수 반환 (-1 시 실패)
    int insertRows(const TableDef& table, int count, DataGenerator& gen);

    // LocalDB / SQL Server: master 연결 후 DB 없으면 자동 생성
    bool ensureDatabase(const std::string& masterConnStr, const std::string& dbName);

    // 로컬 파일 저장 경로 반환 (LOCAL_FILE 모드)
    std::string getLocalDbPath() const { return localDbPath; }

    // 마지막 오류 메시지
    std::string getLastError() const { return lastError; }

private:
    SQLHENV     hEnv      = SQL_NULL_HANDLE;
    SQLHDBC     hDbc      = SQL_NULL_HANDLE;
    bool        connected = false;
    DbType      dbType    = DbType::LOCAL_FILE;
    std::string lastError;
    std::string localDbPath;  // LOCAL_FILE 모드 저장 폴더

    // ---------- ODBC ----------
    void        collectError(SQLSMALLINT handleType, SQLHANDLE handle);
    std::wstring toWide(const std::string& utf8);
    std::string  toUtf8(const std::wstring& wide);
    std::string  getSqlType(const ColumnDef& col) const;
    std::string  quoteValue(const std::string& val, bool isStr) const;

    // ---------- 로컬 파일 (CSV) ----------
    bool connectLocalFile(const std::string& folderPath);
    bool createTableLocalFile(const TableDef& table);
    int  insertRowsLocalFile(const TableDef& table, int count, DataGenerator& gen);
    std::string csvEscape(const std::string& val) const;
};
