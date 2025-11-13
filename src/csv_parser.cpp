#include "csv_parser.h"
#include <sstream>
#include <vector>

CsvParser::CsvParser(std::istream& input, char delimiter, char quote)
    : input_(input), delimiter_(delimiter), quote_(quote) {}

bool CsvParser::has_next() {
    return std::getline(input_, line_).good();
}

std::vector<std::string> CsvParser::next() {
    std::vector<std::string> row;
    std::stringstream ss(line_);
    std::string cell;
    char c;
    bool in_quotes = false;

    while (ss.get(c)) {
        if (c == quote_) {
            in_quotes = !in_quotes;
        } else if (c == delimiter_ && !in_quotes) {
            row.push_back(cell);
            cell.clear();
        } else {
            cell += c;
        }
    }
    row.push_back(cell);

    return row;
}
