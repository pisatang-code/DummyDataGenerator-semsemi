#pragma once
#include <string>
#include <vector>

// DB 타입 (저장 방식 결정)
enum class DbType {
    LOCAL_FILE, // CSV 파일 저장 (설치 불필요, ./db/ 폴더)
    SQLSERVER,  // SQL Server / MSSQL (ODBC)
    SQLITE,     // SQLite (ODBC 드라이버)
    GENERIC     // 기타 ODBC 호환 DB
};

// 컬럼 데이터 타입
enum class ColumnType {
    INT_TYPE,       // 정수
    FLOAT_TYPE,     // 실수 (소수점)
    VARCHAR_TYPE,   // 문자열
    DATE_TYPE,      // 날짜 (YYYY-MM-DD)
    BOOL_TYPE,      // 불리언 (0 / 1)
    KOREAN_NAME,    // 한국 이름
    KOREAN_PHONE,   // 한국 전화번호 (010-XXXX-XXXX)
    EMAIL_TYPE,     // 이메일 주소
    ENUM_TYPE       // 열거형 (선택 목록 중 하나)
};

// 컬럼 정의
struct ColumnDef {
    std::string name;                       // 컬럼명
    ColumnType  type = ColumnType::VARCHAR_TYPE;
    int         minValue    = 0;            // 정수/실수 최솟값
    int         maxValue    = 100;          // 정수/실수 최댓값
    int         maxLength   = 50;           // VARCHAR 최대 길이
    bool        nullable    = false;        // NULL 허용 여부
    std::vector<std::string> enumValues;    // ENUM 선택 목록
};

// 테이블 정의
struct TableDef {
    std::string            tableName;
    std::vector<ColumnDef> columns;
};

// 타입명 문자열 반환 (콘솔 출력용)
inline std::string getTypeName(ColumnType t) {
    switch (t) {
    case ColumnType::INT_TYPE:     return "정수 (INT)";
    case ColumnType::FLOAT_TYPE:   return "실수 (FLOAT)";
    case ColumnType::VARCHAR_TYPE: return "문자열 (VARCHAR)";
    case ColumnType::DATE_TYPE:    return "날짜 (DATE)";
    case ColumnType::BOOL_TYPE:    return "불리언 (BOOL)";
    case ColumnType::KOREAN_NAME:  return "한국 이름";
    case ColumnType::KOREAN_PHONE: return "한국 전화번호";
    case ColumnType::EMAIL_TYPE:   return "이메일";
    case ColumnType::ENUM_TYPE:    return "열거형 (ENUM)";
    default:                       return "알 수 없음";
    }
}

// 문자열 타입 여부 (INSERT 시 따옴표 처리)
inline bool isStringType(ColumnType t) {
    switch (t) {
    case ColumnType::INT_TYPE:
    case ColumnType::FLOAT_TYPE:
    case ColumnType::BOOL_TYPE:
        return false;
    default:
        return true;
    }
}
