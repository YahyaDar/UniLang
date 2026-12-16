#pragma once

#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace unilang {

class Json {
public:
    enum class Kind { Null, Bool, Int, Double, String, Array, Object };

    Json() : kind_(Kind::Null) {}
    Json(std::nullptr_t) : kind_(Kind::Null) {}
    Json(bool b) : kind_(Kind::Bool), bool_val_(b) {}
    Json(int v) : kind_(Kind::Int), int_val_(v) {}
    Json(int64_t v) : kind_(Kind::Int), int_val_(v) {}
    Json(size_t v) : kind_(Kind::Int), int_val_(static_cast<int64_t>(v)) {}
    Json(double d) : kind_(Kind::Double), double_val_(d) {}
    Json(const char* s) : kind_(Kind::String), str_val_(s ? s : "") {}
    Json(std::string s) : kind_(Kind::String), str_val_(std::move(s)) {}

    static Json array() {
        Json j;
        j.kind_ = Kind::Array;
        return j;
    }

    static Json object() {
        Json j;
        j.kind_ = Kind::Object;
        return j;
    }

    void push_back(Json v) {
        if (kind_ != Kind::Array) kind_ = Kind::Array;
        arr_val_.push_back(std::move(v));
    }

    void set(const std::string& key, Json v) {
        if (kind_ != Kind::Object) kind_ = Kind::Object;
        for (auto& kv : obj_val_) {
            if (kv.first == key) {
                kv.second = std::move(v);
                return;
            }
        }
        obj_val_.emplace_back(key, std::move(v));
    }

    std::string dump(int indent = -1) const {
        std::ostringstream oss;
        writeTo(oss, indent, 0);
        return oss.str();
    }

private:
    Kind kind_ = Kind::Null;
    bool bool_val_ = false;
    int64_t int_val_ = 0;
    double double_val_ = 0.0;
    std::string str_val_;
    std::vector<Json> arr_val_;
    std::vector<std::pair<std::string, Json>> obj_val_;

    static void writeEscaped(std::ostringstream& oss, const std::string& s) {
        oss << '"';
        for (unsigned char c : s) {
            switch (c) {
                case '"': oss << "\\\""; break;
                case '\\': oss << "\\\\"; break;
                case '\b': oss << "\\b"; break;
                case '\f': oss << "\\f"; break;
                case '\n': oss << "\\n"; break;
                case '\r': oss << "\\r"; break;
                case '\t': oss << "\\t"; break;
                default:
                    if (c < 0x20) {
                        oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                            << static_cast<int>(c) << std::dec;
                    } else {
                        oss << static_cast<char>(c);
                    }
            }
        }
        oss << '"';
    }

    static void writeIndent(std::ostringstream& oss, int indent, int level) {
        if (indent >= 0) {
            oss << '\n';
            for (int i = 0; i < indent * level; ++i) oss << ' ';
        }
    }

    void writeTo(std::ostringstream& oss, int indent, int level) const {
        switch (kind_) {
            case Kind::Null:
                oss << "null";
                break;
            case Kind::Bool:
                oss << (bool_val_ ? "true" : "false");
                break;
            case Kind::Int:
                oss << int_val_;
                break;
            case Kind::Double:
                if (!std::isfinite(double_val_)) {
                    oss << "null";
                } else {
                    std::ostringstream num;
                    num << std::setprecision(12) << double_val_;
                    std::string s = num.str();
                    oss << s;
                }
                break;
            case Kind::String:
                writeEscaped(oss, str_val_);
                break;
            case Kind::Array:
                oss << '[';
                for (size_t i = 0; i < arr_val_.size(); ++i) {
                    if (i > 0) oss << ',';
                    if (indent >= 0) writeIndent(oss, indent, level + 1);
                    arr_val_[i].writeTo(oss, indent, level + 1);
                }
                if (!arr_val_.empty() && indent >= 0) writeIndent(oss, indent, level);
                oss << ']';
                break;
            case Kind::Object:
                oss << '{';
                for (size_t i = 0; i < obj_val_.size(); ++i) {
                    if (i > 0) oss << ',';
                    if (indent >= 0) writeIndent(oss, indent, level + 1);
                    writeEscaped(oss, obj_val_[i].first);
                    oss << (indent >= 0 ? ": " : ":");
                    obj_val_[i].second.writeTo(oss, indent, level + 1);
                }
                if (!obj_val_.empty() && indent >= 0) writeIndent(oss, indent, level);
                oss << '}';
                break;
        }
    }
};

} // namespace unilang
