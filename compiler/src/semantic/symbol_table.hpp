#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "common/json.hpp"
#include "semantic/units.hpp"

namespace unilang {

struct SymbolEntry {
    std::string name;
    std::string scope_name;
    std::string kind; // "var", "param", "let_var"
    TypeInfo type;
    int line = 1;
    int col = 1;
    std::string ir_name; // unique scoped IR name (handles shadowing cleanly)

    Json toJson() const {
        Json j = Json::object();
        j.set("name", name);
        j.set("scope", scope_name);
        j.set("kind", kind);
        j.set("type", type.toString());
        j.set("line", line);
        j.set("col", col);
        if (type.isFloat()) {
            j.set("unit", type.unit.name);
            j.set("dim", type.unit.dim.toJson());
            j.set("dim_str", type.unit.dim.toString());
            j.set("scale", type.unit.scale);
        } else if (type.isArray() && type.elem_type && type.elem_type->isFloat()) {
            j.set("unit", type.elem_type->unit.name);
            j.set("dim", type.elem_type->unit.dim.toJson());
            j.set("dim_str", type.elem_type->unit.dim.toString());
            j.set("scale", type.elem_type->unit.scale);
        } else {
            j.set("unit", "-");
            j.set("dim_str", "-");
        }
        return j;
    }
};

struct StructFieldInfo {
    std::string name;
    TypeInfo type;
    int offset = 0;
    int byte_size = 8;
};

struct StructTypeInfo {
    std::string name;
    int line = 1;
    int total_bytes = 0;
    std::vector<StructFieldInfo> fields;

    const StructFieldInfo* findField(const std::string& fname) const {
        for (const auto& f : fields) {
            if (f.name == fname) return &f;
        }
        return nullptr;
    }

    Json toJson() const {
        Json j = Json::object();
        j.set("name", name);
        j.set("line", line);
        j.set("total_bytes", total_bytes);
        Json farr = Json::array();
        for (const auto& f : fields) {
            Json fj = Json::object();
            fj.set("name", f.name);
            fj.set("type", f.type.toString());
            fj.set("offset", f.offset);
            fj.set("bytes", f.byte_size);
            if (f.type.isFloat()) {
                fj.set("dim_str", f.type.unit.dim.toString());
                fj.set("unit", f.type.unit.name);
                fj.set("scale", f.type.unit.scale);
            }
            farr.push_back(std::move(fj));
        }
        j.set("fields", std::move(farr));
        return j;
    }
};

struct FuncSignature {
    std::string name;
    TypeInfo return_type;
    std::vector<std::pair<std::string, TypeInfo>> params;
    int line = 1;

    Json toJson() const {
        Json j = Json::object();
        j.set("name", name);
        j.set("return_type", return_type.toString());
        if (return_type.isFloat()) {
            j.set("return_dim", return_type.unit.dim.toString());
        }
        j.set("line", line);
        Json parr = Json::array();
        for (const auto& p : params) {
            Json pj = Json::object();
            pj.set("name", p.first);
            pj.set("type", p.second.toString());
            if (p.second.isFloat()) pj.set("dim_str", p.second.unit.dim.toString());
            parr.push_back(std::move(pj));
        }
        j.set("params", std::move(parr));
        return j;
    }
};

class ScopedSymbolTable {
public:
    void pushScope(const std::string& scope_name) {
        scopes_.push_back(Scope{scope_name, {}});
    }

    void popScope() {
        if (!scopes_.empty()) scopes_.pop_back();
    }

    std::string currentScopeName() const {
        return scopes_.empty() ? "global" : scopes_.back().name;
    }

    bool declare(const SymbolEntry& entry) {
        if (scopes_.empty()) pushScope("global");
        auto& cur = scopes_.back().symbols;
        if (cur.count(entry.name)) return false;
        cur[entry.name] = entry;
        all_recorded_.push_back(entry);
        return true;
    }

    const SymbolEntry* lookup(const std::string& name) const {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            auto f = it->symbols.find(name);
            if (f != it->symbols.end()) return &f->second;
        }
        return nullptr;
    }

    const std::vector<SymbolEntry>& allRecordedSymbols() const {
        return all_recorded_;
    }

private:
    struct Scope {
        std::string name;
        std::unordered_map<std::string, SymbolEntry> symbols;
    };

    std::vector<Scope> scopes_;
    std::vector<SymbolEntry> all_recorded_;
};

} // namespace unilang
