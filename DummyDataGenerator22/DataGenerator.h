#pragma once
#include "DataTypes.h"
#include <random>
#include <string>
#include <vector>

// 더미 데이터 생성기
// 각 컬럼 타입에 맞는 랜덤 값을 생성한다.
class DataGenerator {
public:
    DataGenerator();

    // 컬럼 정의에 따라 랜덤 값 문자열 반환
    std::string generate(const ColumnDef& col);

private:
    std::mt19937 rng;

    std::string genInt(int min, int max);
    std::string genFloat(int min, int max);
    std::string genVarchar(int maxLen);
    std::string genDate();
    std::string genBool();
    std::string genKoreanName();
    std::string genKoreanPhone();
    std::string genEmail();
    std::string genEnum(const std::vector<std::string>& values);

    int    randInt(int min, int max);
    double randDouble(double min, double max);
};
