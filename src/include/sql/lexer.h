#pragma once

#include <cctype>
#include <stdexcept>
#include <string>
#include <vector>

namespace leichtdb {

enum class TokenType { IDENT, NUMBER, STRING, SYMBOL, END };

struct Token {
  TokenType type;
  std::string text;
};

inline auto ToUpper(std::string s) -> std::string {
  for (auto &c : s) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return s;
}

inline auto Tokenize(const std::string &sql) -> std::vector<Token> {
  std::vector<Token> tokens;
  size_t i = 0;

  while (i < sql.size()) {
    unsigned char c = static_cast<unsigned char>(sql[i]);

    // skip whitespace
    if (std::isspace(c)) {
      i++;
      continue;
    }

    // word: keyword or name (SELECT, users, id, ...)
    if (std::isalpha(c) || c == '_') {
      size_t start = i;
      while (i < sql.size() && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_')) {
        i++;
      }
      tokens.push_back({TokenType::IDENT, sql.substr(start, i - start)});
      continue;
    }

    // number (a '-' directly before a digit is part of the number)
    bool negative = c == '-' && i + 1 < sql.size() && std::isdigit(static_cast<unsigned char>(sql[i + 1]));
    if (std::isdigit(c) || negative) {
      size_t start = i;
      i++;
      while (i < sql.size() && std::isdigit(static_cast<unsigned char>(sql[i]))) {
        i++;
      }
      tokens.push_back({TokenType::NUMBER, sql.substr(start, i - start)});
      continue;
    }

    // string literal: 'text', with '' meaning one quote inside
    if (c == '\'') {
      i++;
      std::string s;
      bool closed = false;
      while (i < sql.size()) {
        if (sql[i] == '\'') {
          if (i + 1 < sql.size() && sql[i + 1] == '\'') {
            s += '\'';
            i += 2;
            continue;
          }
          closed = true;
          i++;
          break;
        }
        s += sql[i++];
      }
      if (!closed) {
        throw std::runtime_error("unterminated string literal");
      }
      tokens.push_back({TokenType::STRING, s});
      continue;
    }

    // two-character symbols first, so "<=" isn't read as "<" then "="
    if (i + 1 < sql.size()) {
      std::string two = sql.substr(i, 2);
      if (two == "<=" || two == ">=" || two == "!=" || two == "<>") {
        tokens.push_back({TokenType::SYMBOL, two});
        i += 2;
        continue;
      }
    }

    // one-character symbols
    if (std::string("(),*;=<>").find(static_cast<char>(c)) != std::string::npos) {
      tokens.push_back({TokenType::SYMBOL, std::string(1, static_cast<char>(c))});
      i++;
      continue;
    }

    throw std::runtime_error(std::string("unexpected character '") + static_cast<char>(c) + "'");
  }

  tokens.push_back({TokenType::END, ""});
  return tokens;
}

}  // namespace leichtdb