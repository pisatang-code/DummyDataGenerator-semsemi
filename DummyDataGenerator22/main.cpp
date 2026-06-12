#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sstream>

#include "DataTypes.h"
#include "DataGenerator.h"
#include "DatabaseManager.h"

// ----------------------------------------------------------------
// 콘솔 출력 유틸리티
// ----------------------------------------------------------------

static void setColor(WORD color) {
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), color);
}

static void resetColor() {
    setColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}

static void printTitle(const char* title) {
    setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    printf("\n============================================\n");
    printf("  %s\n", title);
    printf("============================================\n");
    resetColor();
}

static void printSuccess(const char* msg) {
    setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    printf("[성공] %s\n", msg);
    resetColor();
}

static void printError(const char* msg) {
    setColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
    printf("[오류] %s\n", msg);
    resetColor();
}

static void printInfo(const char* msg) {
    setColor(FOREGROUND_BLUE | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    printf("[정보] %s\n", msg);
    resetColor();
}

static void printWarn(const char* msg) {
    setColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    printf("[경고] %s\n", msg);
    resetColor();
}

// ----------------------------------------------------------------
// 입력 유틸리티
// ----------------------------------------------------------------

static std::string inputLine(const char* prompt) {
    printf("%s", prompt);
    fflush(stdout);
    char buf[1024] = {};
    if (!fgets(buf, sizeof(buf), stdin)) return "";
    std::string s = buf;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
        s.pop_back();
    return s;
}

static int inputInt(const char* prompt, int defaultVal = 0) {
    std::string s = inputLine(prompt);
    if (s.empty()) return defaultVal;
    try { return std::stoi(s); }
    catch (...) { return defaultVal; }
}

// 숫자 외 입력 시 재입력 요구 (엔터 = defaultVal)
static int inputIntStrict(const char* prompt, int defaultVal) {
    while (true) {
        std::string s = inputLine(prompt);
        if (s.empty()) return defaultVal;
        bool ok = true;
        bool hasMinus = (s[0] == '-');
        size_t start = hasMinus ? 1 : 0;
        if (start >= s.size()) ok = false;
        for (size_t i = start; i < s.size() && ok; ++i)
            if (s[i] < '0' || s[i] > '9') ok = false;
        if (ok) {
            try { return std::stoi(s); } catch (...) {}
        }
        printf("  숫자를 입력하세요.\n");
    }
}

// ----------------------------------------------------------------
// UTF-8 디스플레이 폭 계산 (한글 등 CJK = 2칸, ASCII = 1칸)
// ----------------------------------------------------------------

static int displayWidth(const std::string& s) {
    int width = 0;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = 0;
        int bytes = 1;
        if      (c < 0x80)  { cp = c;                    bytes = 1; }
        else if (c < 0xE0)  { cp = c & 0x1F;             bytes = 2; }
        else if (c < 0xF0)  { cp = c & 0x0F;             bytes = 3; }
        else                { cp = c & 0x07;             bytes = 4; }
        for (int b = 1; b < bytes && i + b < s.size(); ++b)
            cp = (cp << 6) | ((unsigned char)s[i + b] & 0x3F);
        i += bytes;
        // CJK Unified, Hangul, Fullwidth 등 = 2칸
        bool wide = (cp >= 0x1100 && cp <= 0x11FF) ||
                    (cp >= 0x2E80 && cp <= 0x9FFF) ||
                    (cp >= 0xA000 && cp <= 0xA4CF) ||
                    (cp >= 0xAC00 && cp <= 0xD7AF) ||
                    (cp >= 0xF900 && cp <= 0xFAFF) ||
                    (cp >= 0xFE30 && cp <= 0xFE4F) ||
                    (cp >= 0xFF00 && cp <= 0xFF60) ||
                    (cp >= 0xFFE0 && cp <= 0xFFE6);
        width += wide ? 2 : 1;
    }
    return width;
}

// displayWidth 기준으로 targetWidth까지 공백 패딩
static std::string padRight(const std::string& s, int targetWidth) {
    int dw = displayWidth(s);
    int pad = targetWidth - dw;
    if (pad <= 0) return s;
    return s + std::string(pad, ' ');
}

// ----------------------------------------------------------------
// 테이블 정의 출력
// ----------------------------------------------------------------

static void printTableDef(const TableDef& table) {
    printf("\n  [테이블명] %s\n", table.tableName.c_str());
    printf("  %s %s %s %s\n",
        padRight("번호", 4).c_str(),
        padRight("컬럼명", 20).c_str(),
        padRight("타입", 22).c_str(),
        "설정");
    printf("  %s\n", std::string(70, '-').c_str());
    for (size_t i = 0; i < table.columns.size(); ++i) {
        const ColumnDef& c = table.columns[i];
        std::string settings;
        if (c.type == ColumnType::INT_TYPE || c.type == ColumnType::FLOAT_TYPE)
            settings = "범위: " + std::to_string(c.minValue) + " ~ " + std::to_string(c.maxValue);
        else if (c.type == ColumnType::VARCHAR_TYPE)
            settings = "최대: " + std::to_string(c.maxLength) + "자";
        else if (c.type == ColumnType::ENUM_TYPE)
            settings = "항목 " + std::to_string(c.enumValues.size()) + "개";
        if (c.nullable) settings += " (NULL 허용)";

        std::string numStr = std::to_string(i + 1);
        printf("  %s %s %s %s\n",
            padRight(numStr, 4).c_str(),
            padRight(c.name, 20).c_str(),
            padRight(getTypeName(c.type), 22).c_str(),
            settings.c_str());
    }
}

// ----------------------------------------------------------------
// 샘플 데이터 미리보기
// ----------------------------------------------------------------

static void previewData(const TableDef& table, int previewCount = 3) {
    DataGenerator gen;
    printf("\n  -- 샘플 미리보기 (상위 %d개) --\n", previewCount);

    // 헤더
    printf("  ");
    for (const auto& col : table.columns) {
        printf("%s", padRight(col.name, 18).c_str());
    }
    printf("\n  %s\n", std::string(18 * (int)table.columns.size(), '-').c_str());

    // 데이터 행
    for (int i = 0; i < previewCount; ++i) {
        printf("  ");
        for (const auto& col : table.columns) {
            std::string val = gen.generate(col);
            std::string orig = val;
            // 디스플레이 폭 기준으로 15칸 초과 시 자르기 (UTF-8 안전)
            while (displayWidth(val) > 15 && !val.empty()) {
                while (val.size() > 1 && ((unsigned char)val.back() & 0xC0) == 0x80)
                    val.pop_back();
                if (!val.empty()) val.pop_back();
            }
            if (val != orig) val += "..";
            printf("%s", padRight(val, 18).c_str());
        }
        printf("\n");
    }
}

// ----------------------------------------------------------------
// 기본 예제 테이블 (dummy_users)
// ----------------------------------------------------------------

static TableDef buildDefaultTable() {
    TableDef t;
    t.tableName = "dummy_users";

    ColumnDef name;  name.name = "user_name"; name.type = ColumnType::KOREAN_NAME;
    t.columns.push_back(name);

    ColumnDef email; email.name = "email"; email.type = ColumnType::EMAIL_TYPE;
    t.columns.push_back(email);

    ColumnDef phone; phone.name = "phone"; phone.type = ColumnType::KOREAN_PHONE;
    t.columns.push_back(phone);

    ColumnDef age;   age.name = "age"; age.type = ColumnType::INT_TYPE;
    age.minValue = 20; age.maxValue = 65;
    t.columns.push_back(age);

    ColumnDef score; score.name = "score"; score.type = ColumnType::FLOAT_TYPE;
    score.minValue = 0; score.maxValue = 100;
    t.columns.push_back(score);

    ColumnDef active; active.name = "is_active"; active.type = ColumnType::BOOL_TYPE;
    t.columns.push_back(active);

    ColumnDef regDate; regDate.name = "reg_date"; regDate.type = ColumnType::DATE_TYPE;
    t.columns.push_back(regDate);

    ColumnDef dept; dept.name = "department"; dept.type = ColumnType::ENUM_TYPE;
    dept.enumValues = { "개발팀", "마케팅팀", "영업팀", "인사팀", "운영팀", "기획팀" };
    t.columns.push_back(dept);

    return t;
}

// ----------------------------------------------------------------
// 컬럼 타입 선택 (사용자 설정)
// ----------------------------------------------------------------

static ColumnDef configureColumn() {
    ColumnDef col;

    printf("  타입 선택:\n");
    printf("    1. 정수 (INT)\n");
    printf("    2. 실수 (FLOAT)\n");
    printf("    3. 문자열 (VARCHAR)\n");
    printf("    4. 날짜 (DATE)\n");
    printf("    5. 불리언 (BOOL)\n");
    printf("    6. 한국 이름\n");
    printf("    7. 한국 전화번호\n");
    printf("    8. 이메일\n");
    printf("    9. 열거형 (ENUM)\n");

    int choice = 0;
    while (true) {
        std::string raw = inputLine("  타입 선택 (1~9, 엔터=3): ");
        if (raw.empty()) { choice = 3; break; }
        bool allDigit = true;
        for (char c : raw) { if (c < '0' || c > '9') { allDigit = false; break; } }
        if (allDigit) {
            try { choice = std::stoi(raw); } catch (...) { choice = 0; }
        }
        if (choice >= 1 && choice <= 9) break;
        printf("  1~9 사이의 숫자를 입력하세요.\n");
        choice = 0;
    }

    switch (choice) {
    case 1:
        col.type = ColumnType::INT_TYPE;
        col.minValue = inputIntStrict("  최솟값 (기본=0, 엔터 시 0): ", 0);
        col.maxValue = inputIntStrict("  최댓값 (기본=100, 엔터 시 100): ", 100);
        break;
    case 2:
        col.type = ColumnType::FLOAT_TYPE;
        col.minValue = inputIntStrict("  최솟값 (기본=0, 엔터 시 0): ", 0);
        col.maxValue = inputIntStrict("  최댓값 (기본=100, 엔터 시 100): ", 100);
        break;
    case 3:
        col.type = ColumnType::VARCHAR_TYPE;
        col.maxLength = inputIntStrict("  최대 길이 (기본=50, 엔터 시 50): ", 50);
        break;
    case 4:  col.type = ColumnType::DATE_TYPE;    break;
    case 5:  col.type = ColumnType::BOOL_TYPE;    break;
    case 6:  col.type = ColumnType::KOREAN_NAME;  break;
    case 7:  col.type = ColumnType::KOREAN_PHONE; break;
    case 8:  col.type = ColumnType::EMAIL_TYPE;   break;
    case 9:
        col.type = ColumnType::ENUM_TYPE;
        printf("  열거형 값을 입력하세요 (빈 입력 시 완료):\n");
        while (true) {
            std::string val = inputLine("    값: ");
            if (val.empty()) break;
            col.enumValues.push_back(val);
        }
        break;
    default:
        col.type = ColumnType::VARCHAR_TYPE;
    }

    std::string yn = inputLine("  NULL 허용? (y/N): ");
    col.nullable = (yn == "y" || yn == "Y");

    return col;
}

// ----------------------------------------------------------------
// 테이블 직접 설정
// ----------------------------------------------------------------

static TableDef configureTable() {
    TableDef table;
    std::string name = inputLine("테이블명 (기본=my_table): ");
    table.tableName = name.empty() ? "my_table" : name;

    printf("컬럼을 추가합니다. 컬럼명을 빈칸으로 입력하면 완료됩니다.\n");

    while (true) {
        printf("\n");
        std::string colName = inputLine("컬럼명 (완료시 엔터): ");
        if (colName.empty()) break;

        ColumnDef col = configureColumn();
        col.name = colName;
        table.columns.push_back(col);
        printf("  -> '%s' 컬럼이 추가되었습니다.\n", col.name.c_str());
    }
    return table;
}

// ----------------------------------------------------------------
// DB 연결 설정
// ----------------------------------------------------------------

static bool setupConnection(DatabaseManager& dbm) {
    printf("\nDB 타입을 선택하세요:\n");
    printf("  1. 로컬 파일 (CSV)  ← 설치 불필요, .\\db\\ 폴더에 자동 저장\n");
    printf("  2. SQL Server (MSSQL)\n");
    printf("  3. SQLite           (SQLite3 ODBC Driver 별도 설치 필요)\n");
    printf("  4. 연결 문자열 직접 입력\n");

    int choice = inputInt("선택 (1~4, 기본=1): ", 1);
    std::string connStr;

    switch (choice) {
    case 1: {
        // 로컬 CSV 파일 저장 - 설치/로그인 불필요
        std::string folder = inputLine("저장 폴더 (기본=.\\db): ");
        if (folder.empty()) folder = ".\\db";
        connStr = folder;
        dbm.setDbType(DbType::LOCAL_FILE);
        printf("  저장 경로: %s\\\n", folder.c_str());
        break;
    }
    case 2: {
        std::string server = inputLine("서버명 (예: localhost\\SQLEXPRESS): ");
        std::string db     = inputLine("데이터베이스명: ");
        std::string authYn = inputLine("SQL 인증 사용? (y=SQL인증, N=Windows인증): ");
        if (authYn == "y" || authYn == "Y") {
            std::string uid = inputLine("사용자명: ");
            std::string pwd = inputLine("비밀번호: ");
            connStr = "Driver={SQL Server};Server=" + server +
                      ";Database=" + db + ";UID=" + uid + ";PWD=" + pwd + ";";
        } else {
            connStr = "Driver={SQL Server};Server=" + server +
                      ";Database=" + db + ";Trusted_Connection=yes;";
        }
        dbm.setDbType(DbType::SQLSERVER);
        break;
    }
    case 3: {
        std::string dbPath = inputLine("SQLite DB 파일 경로 (예: C:\\test\\dummy.db): ");
        connStr = "Driver={SQLite3 ODBC Driver};Database=" + dbPath + ";";
        dbm.setDbType(DbType::SQLITE);
        break;
    }
    default:
        connStr = inputLine("연결 문자열: ");
        dbm.setDbType(DbType::GENERIC);
        break;
    }

    printInfo("DB 연결 시도 중...");
    if (dbm.connect(connStr)) {
        if (dbm.getLocalDbPath().empty()) {
            printSuccess("DB 연결 성공!");
        } else {
            std::string msg = "로컬 파일 연결 성공! 저장 경로: " + dbm.getLocalDbPath();
            printSuccess(msg.c_str());
        }
        return true;
    }
    std::string err = "연결 실패: " + dbm.getLastError();
    printError(err.c_str());
    return false;
}

// ----------------------------------------------------------------
// 데이터 생성 및 삽입
// ----------------------------------------------------------------

static void runInsert(DatabaseManager& dbm, TableDef& table) {
    if (!dbm.isConnected()) {
        printError("DB에 연결되어 있지 않습니다. 먼저 DB를 연결하세요. (메뉴 1)");
        return;
    }
    if (table.columns.empty()) {
        printError("테이블이 설정되어 있지 않습니다. (메뉴 2 또는 3)");
        return;
    }

    previewData(table, 3);

    int rowCount = inputInt("\n삽입할 행 수 (기본=10): ", 10);
    if (rowCount <= 0) {
        printError("1 이상의 값을 입력하세요.");
        return;
    }

    std::string createYn = inputLine("테이블 자동 생성? (Y/n): ");
    if (createYn != "n" && createYn != "N") {
        printf("테이블 생성 중...\n");
        if (dbm.createTable(table)) {
            printSuccess("테이블 준비 완료.");
        } else {
            std::string err = "테이블 생성 실패: " + dbm.getLastError();
            printWarn(err.c_str());
            printInfo("기존 테이블에 데이터를 삽입합니다.");
        }
    }

    printf("데이터 삽입 시작... (%d 행)\n", rowCount);
    DataGenerator gen;
    int inserted = dbm.insertRows(table, rowCount, gen);

    if (inserted >= 0) {
        std::string msg = std::to_string(inserted) + "개 행 삽입 완료. (실패: "
            + std::to_string(rowCount - inserted) + "개)";
        printSuccess(msg.c_str());
        if (!dbm.getLocalDbPath().empty()) {
            std::string path = "  파일 위치: " + dbm.getLocalDbPath() + table.tableName + ".csv";
            printInfo(path.c_str());
        }
    } else {
        std::string err = "삽입 실패: " + dbm.getLastError();
        printError(err.c_str());
    }
}

// ----------------------------------------------------------------
// 메인
// ----------------------------------------------------------------

int main() {
    // UTF-8 콘솔 설정
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    // 콘솔 폰트를 Consolas로 변경 (한글 표시 개선)
    CONSOLE_FONT_INFOEX fi = { sizeof(CONSOLE_FONT_INFOEX) };
    GetCurrentConsoleFontEx(GetStdHandle(STD_OUTPUT_HANDLE), FALSE, &fi);
    wcscpy_s(fi.FaceName, L"Consolas");
    SetCurrentConsoleFontEx(GetStdHandle(STD_OUTPUT_HANDLE), FALSE, &fi);

    DatabaseManager dbm;
    TableDef        currentTable;

    printTitle("더미 데이터 생성 도구 v1.0 (POC)");
    printInfo("테스트용 더미 데이터를 생성하여 DB에 자동 삽입합니다.");
    printf("\n  지원 DB: SQL Server, SQLite (ODBC 드라이버 필요)\n");

    while (true) {
        printf("\n");
        setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        printf("=== 메인 메뉴 ");
        resetColor();
        if (dbm.isConnected()) {
            setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
            printf("[DB 연결됨]");
        } else {
            setColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
            printf("[DB 미연결]");
        }
        printf("\n");
        resetColor();

        printf("  1. DB 연결 설정\n");
        printf("  2. 테이블 직접 설정\n");
        printf("  3. 기본 예제 불러오기 (dummy_users)\n");
        printf("  4. 현재 설정 확인 / 미리보기\n");
        printf("  5. 데이터 생성 및 삽입 실행\n");
        printf("  6. DB 연결 해제\n");
        printf("  7. 종료\n");

        int choice = inputInt("\n선택 (1~7): ", 7);

        switch (choice) {
        case 1:
            setupConnection(dbm);
            break;

        case 2:
            currentTable = configureTable();
            if (!currentTable.columns.empty()) {
                printSuccess("테이블 설정 완료.");
                printTableDef(currentTable);
            } else {
                printWarn("컬럼이 없어 설정이 저장되지 않았습니다.");
            }
            break;

        case 3:
            currentTable = buildDefaultTable();
            printSuccess("기본 예제 (dummy_users) 로드 완료.");
            printTableDef(currentTable);
            break;

        case 4:
            if (currentTable.columns.empty()) {
                printInfo("테이블이 설정되지 않았습니다. (메뉴 2 또는 3 선택)");
            } else {
                printTableDef(currentTable);
                previewData(currentTable, 5);
            }
            break;

        case 5:
            runInsert(dbm, currentTable);
            break;

        case 6:
            dbm.disconnect();
            printSuccess("DB 연결을 해제했습니다.");
            break;

        case 7:
            printf("프로그램을 종료합니다.\n");
            return 0;

        default:
            printError("올바른 번호를 선택하세요 (1~7).");
        }
    }

    return 0;
}
