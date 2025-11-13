#pragma once

#include <iostream>
#include <vector>
#include <string>

class CsvParser {
public:
    CsvParser(std::istream& input, char delimiter = ',', char quote = '"');

    bool has_next();
    std::vector<std::string> next();

private:
    std::istream& input_;
    char delimiter_;
    char quote_;
    std::string line_;
};
