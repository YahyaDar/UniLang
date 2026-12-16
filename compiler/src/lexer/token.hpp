#pragma once

#include <string>
#include <vector>
#include "common/json.hpp"

namespace unilang {

struct SourceLoc {
    int line = 1;
    int col = 1;
};

struct TokenRecord {
    std::string type;
    std::string category; // KEYWORD, IDENT, LITERAL, UNIT, OPERATOR, PUNCT
    std::string lexeme;
    int line = 1;
    int col = 1;

    Json toJson() const {
        Json j = Json::object();
        j.set("type", type);
        j.set("category", category);
        j.set("lexeme", lexeme);
        j.set("line", line);
        j.set("col", col);
        return j;
    }
};

struct Diagnostic {
    std::string stage;   // "lexer", "parser", "semantic"
    std::string severity = "error";
    int line = 1;
    int col = 1;
    std::string message;
    std::string detail;
    std::string left_type;
    std::string left_dim;
    std::string right_type;
    std::string right_dim;

    Diagnostic() = default;
    Diagnostic(std::string st, std::string sev, int ln, int cl, std::string msg, std::string det = "",
               std::string lt = "", std::string ld = "", std::string rt = "", std::string rd = "")
        : stage(std::move(st)), severity(std::move(sev)), line(ln), col(cl),
          message(std::move(msg)), detail(std::move(det)),
          left_type(std::move(lt)), left_dim(std::move(ld)),
          right_type(std::move(rt)), right_dim(std::move(rd)) {}

    Json toJson() const {
        Json j = Json::object();
        j.set("stage", stage);
        j.set("severity", severity);
        j.set("line", line);
        j.set("col", col);
        j.set("message", message);
        if (!detail.empty()) j.set("detail", detail);
        if (!left_type.empty()) j.set("left_type", left_type);
        if (!left_dim.empty()) j.set("left_dim", left_dim);
        if (!right_type.empty()) j.set("right_type", right_type);
        if (!right_dim.empty()) j.set("right_dim", right_dim);
        return j;
    }
};

} // namespace unilang
