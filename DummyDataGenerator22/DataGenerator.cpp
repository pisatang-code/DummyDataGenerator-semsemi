#include "DataGenerator.h"
#include <sstream>
#include <iomanip>
#include <ctime>
#include <algorithm>

// 한국 성씨
static const std::vector<std::string> LAST_NAMES = {
    "김", "이", "박", "최", "정", "강", "조", "윤", "장", "임",
    "한", "오", "서", "신", "권", "황", "안", "송", "류", "전",
    "홍", "고", "문", "양", "손", "배", "백", "허", "유", "남"
};

// 이름 앞 음절
static const std::vector<std::string> FIRST_SYLS = {
    "지", "민", "서", "예", "은", "현", "재", "준", "수", "진",
    "유", "나", "혁", "연", "선", "미", "아", "영", "희", "경",
    "도", "성", "우", "하", "태", "세", "다", "정", "승", "기"
};

// 이름 뒤 음절
static const std::vector<std::string> SECOND_SYLS = {
    "원", "호", "린", "아", "나", "훈", "빈", "혁", "우", "이",
    "영", "진", "수", "정", "기", "욱", "민", "서", "희", "현",
    "준", "연", "석", "은", "별", "솔", "람", "산", "을", "음"
};

// 이메일 도메인
static const std::vector<std::string> EMAIL_DOMAINS = {
    "gmail.com", "naver.com", "kakao.com", "daum.net",
    "hanmail.net", "outlook.com", "nate.com", "yahoo.co.kr"
};

// 이메일 ID에 사용할 문자
static const std::string EMAIL_CHARS = "abcdefghijklmnopqrstuvwxyz0123456789";

// 무작위 문자열용 문자
static const std::string ALPHANUM = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

DataGenerator::DataGenerator() {
    rng.seed(static_cast<unsigned>(std::time(nullptr)));
}

int DataGenerator::randInt(int min, int max) {
    if (min >= max) return min;
    std::uniform_int_distribution<int> dist(min, max);
    return dist(rng);
}

double DataGenerator::randDouble(double min, double max) {
    std::uniform_real_distribution<double> dist(min, max);
    return dist(rng);
}

std::string DataGenerator::genInt(int min, int max) {
    return std::to_string(randInt(min, max));
}

std::string DataGenerator::genFloat(int min, int max) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << randDouble(min, max);
    return oss.str();
}

std::string DataGenerator::genVarchar(int maxLen) {
    int len = randInt(3, (std::min)(maxLen, 16));
    std::string result;
    result.reserve(len);
    for (int i = 0; i < len; ++i) {
        result += ALPHANUM[randInt(0, (int)ALPHANUM.size() - 1)];
    }
    return result;
}

std::string DataGenerator::genDate() {
    int year  = randInt(2020, 2025);
    int month = randInt(1, 12);
    int day   = randInt(1, 28);
    std::ostringstream oss;
    oss << year << "-"
        << std::setw(2) << std::setfill('0') << month << "-"
        << std::setw(2) << std::setfill('0') << day;
    return oss.str();
}

std::string DataGenerator::genBool() {
    return randInt(0, 1) ? "1" : "0";
}

std::string DataGenerator::genKoreanName() {
    std::string name = LAST_NAMES[randInt(0, (int)LAST_NAMES.size() - 1)];
    name += FIRST_SYLS[randInt(0, (int)FIRST_SYLS.size() - 1)];
    // 50% 확률로 두 글자 이름
    if (randInt(0, 1)) {
        name += SECOND_SYLS[randInt(0, (int)SECOND_SYLS.size() - 1)];
    }
    return name;
}

std::string DataGenerator::genKoreanPhone() {
    std::ostringstream oss;
    oss << "010-"
        << std::setw(4) << std::setfill('0') << randInt(1000, 9999)
        << "-"
        << std::setw(4) << std::setfill('0') << randInt(1000, 9999);
    return oss.str();
}

std::string DataGenerator::genEmail() {
    int idLen = randInt(5, 12);
    std::string username;
    username.reserve(idLen + 4);
    for (int i = 0; i < idLen; ++i) {
        username += EMAIL_CHARS[randInt(0, (int)EMAIL_CHARS.size() - 1)];
    }
    username += std::to_string(randInt(1, 999));
    const std::string& domain = EMAIL_DOMAINS[randInt(0, (int)EMAIL_DOMAINS.size() - 1)];
    return username + "@" + domain;
}

std::string DataGenerator::genEnum(const std::vector<std::string>& values) {
    if (values.empty()) return "";
    return values[randInt(0, (int)values.size() - 1)];
}

std::string DataGenerator::generate(const ColumnDef& col) {
    // nullable 컬럼: 10% 확률로 NULL 반환
    if (col.nullable && randInt(0, 9) == 0) {
        return "NULL";
    }
    switch (col.type) {
    case ColumnType::INT_TYPE:     return genInt(col.minValue, col.maxValue);
    case ColumnType::FLOAT_TYPE:   return genFloat(col.minValue, col.maxValue);
    case ColumnType::VARCHAR_TYPE: return genVarchar(col.maxLength);
    case ColumnType::DATE_TYPE:    return genDate();
    case ColumnType::BOOL_TYPE:    return genBool();
    case ColumnType::KOREAN_NAME:  return genKoreanName();
    case ColumnType::KOREAN_PHONE: return genKoreanPhone();
    case ColumnType::EMAIL_TYPE:   return genEmail();
    case ColumnType::ENUM_TYPE:    return genEnum(col.enumValues);
    default:                       return "";
    }
}
