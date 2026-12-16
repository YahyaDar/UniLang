#pragma once

#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/json.hpp"

namespace unilang {

struct Dimension {
    int L = 0; // Length (m)
    int M = 0; // Mass (kg)
    int T = 0; // Time (s)

    bool operator==(const Dimension& o) const {
        return L == o.L && M == o.M && T == o.T;
    }
    bool operator!=(const Dimension& o) const { return !(*this == o); }

    Dimension operator+(const Dimension& o) const {
        return {L + o.L, M + o.M, T + o.T};
    }
    Dimension operator-(const Dimension& o) const {
        return {L - o.L, M - o.M, T - o.T};
    }
    Dimension operator*(int exp) const {
        return {L * exp, M * exp, T * exp};
    }

    bool isDimensionless() const { return L == 0 && M == 0 && T == 0; }

    std::string toString() const {
        std::ostringstream oss;
        oss << "[L=" << L << ", M=" << M << ", T=" << T << "]";
        return oss.str();
    }

    Json toJson() const {
        Json j = Json::object();
        j.set("L", L);
        j.set("M", M);
        j.set("T", T);
        return j;
    }
};

struct Unit {
    Dimension dim{0, 0, 0};
    double scale = 1.0;  // Factor to canonical SI (m, kg, s)
    double offset = 0.0; // Affine offset (0 for multiplicative physical units)
    std::string name = "1";

    static Unit dimensionless() {
        return Unit{{0, 0, 0}, 1.0, 0.0, "1"};
    }

    bool isDimensionless() const {
        return dim.isDimensionless() && isScaleEqual(1.0);
    }

    bool isScaleEqual(double other_scale) const {
        if (other_scale == 0.0) return scale == 0.0;
        return std::fabs(scale / other_scale - 1.0) < 1e-9;
    }

    bool sameDimension(const Unit& o) const { return dim == o.dim; }

    bool sameUnit(const Unit& o) const {
        return dim == o.dim && isScaleEqual(o.scale);
    }

    // Multiplier to convert a value in `this` unit into `target` unit
    double conversionFactorTo(const Unit& target) const {
        return scale / target.scale;
    }

    static std::string canonicalNameFor(const Dimension& d, double s) {
        auto approx = [&](double target) {
            return std::fabs(s / target - 1.0) < 1e-7;
        };

        if (d == Dimension{0, 0, 0} && approx(1.0)) return "1";
        if (d == Dimension{1, 0, 0}) {
            if (approx(1.0)) return "m";
            if (approx(1000.0)) return "km";
            if (approx(0.01)) return "cm";
            if (approx(0.001)) return "mm";
            if (approx(0.3048)) return "ft";
            if (approx(1609.344)) return "mi";
        }
        if (d == Dimension{0, 1, 0}) {
            if (approx(1.0)) return "kg";
            if (approx(1e-3)) return "g";
            if (approx(1e-6)) return "mg";
            if (approx(0.45359237)) return "lb";
        }
        if (d == Dimension{0, 0, 1}) {
            if (approx(1.0)) return "s";
            if (approx(1e-3)) return "ms";
            if (approx(60.0)) return "min";
            if (approx(3600.0)) return "hr";
        }
        if (d == Dimension{3, 0, 0}) {
            if (approx(1.0)) return "m3";
            if (approx(1e-3)) return "L";
            if (approx(1e-6)) return "mL";
        }
        if (d == Dimension{1, 0, -1}) {
            if (approx(1.0)) return "m/s";
            if (approx(1000.0 / 3600.0)) return "km/hr";
            if (approx(0.3048)) return "ft/s";
        }
        if (d == Dimension{1, 0, -2} && approx(1.0)) return "m/s^2";
        if (d == Dimension{1, 1, -2}) {
            if (approx(1.0)) return "N";
            if (approx(1000.0)) return "kN";
            if (approx(4.4482216)) return "lbf";
        }
        if (d == Dimension{1, 1, -1}) {
            if (approx(1.0)) return "N*s";
            if (approx(4.4482216)) return "lbf*s";
        }
        if (d == Dimension{2, 1, -2} && approx(1.0)) return "J";
        if (d == Dimension{2, 1, -3} && approx(1.0)) return "W";
        if (d == Dimension{3, 0, -1}) {
            if (approx(1e-6 / 3600.0)) return "mL/hr";
            if (approx(1e-3 / 3600.0)) return "L/hr";
            if (approx(1e-6 / 60.0)) return "mL/min";
        }
        if (d == Dimension{0, 1, -1}) {
            if (approx(1e-6 / 3600.0)) return "mg/hr";
            if (approx(1e-6 / 60.0)) return "mg/min";
            if (approx(1.0)) return "kg/s";
        }
        if (d == Dimension{-3, 1, 0}) {
            if (approx(1.0)) return "mg/mL";
        }
        if (d == Dimension{0, 0, -1}) {
            if (approx(1e-6 / 3600.0)) return "mg/kg/hr";
            if (approx(1.0)) return "1/s";
        }

        // Fallback: construct canonical SI dimension expression
        std::vector<std::string> num;
        std::vector<std::string> den;
        auto pushPart = [&](const std::string& sym, int exp) {
            if (exp > 0) {
                num.push_back(exp == 1 ? sym : sym + "^" + std::to_string(exp));
            } else if (exp < 0) {
                int p = -exp;
                den.push_back(p == 1 ? sym : sym + "^" + std::to_string(p));
            }
        };
        pushPart("m", d.L);
        pushPart("kg", d.M);
        pushPart("s", d.T);

        std::string res;
        if (num.empty()) {
            res = "1";
        } else {
            for (size_t i = 0; i < num.size(); ++i) {
                if (i > 0) res += "*";
                res += num[i];
            }
        }
        if (!den.empty()) {
            res += "/";
            if (den.size() > 1) res += "(";
            for (size_t i = 0; i < den.size(); ++i) {
                if (i > 0) res += "*";
                res += den[i];
            }
            if (den.size() > 1) res += ")";
        }
        if (!approx(1.0)) {
            std::ostringstream oss;
            oss << res << " [x" << std::setprecision(6) << s << "]";
            return oss.str();
        }
        return res;
    }

    static Unit multiply(const Unit& a, const Unit& b) {
        Dimension d = a.dim + b.dim;
        double s = a.scale * b.scale;
        return Unit{d, s, 0.0, canonicalNameFor(d, s)};
    }

    static Unit divide(const Unit& a, const Unit& b) {
        Dimension d = a.dim - b.dim;
        double s = a.scale / b.scale;
        return Unit{d, s, 0.0, canonicalNameFor(d, s)};
    }

    static Unit power(const Unit& a, int exp) {
        Dimension d = a.dim * exp;
        double s = std::pow(a.scale, exp);
        return Unit{d, s, 0.0, canonicalNameFor(d, s)};
    }

    Json toJson() const {
        Json j = Json::object();
        j.set("name", name);
        j.set("dim", dim.toJson());
        j.set("dim_str", dim.toString());
        j.set("scale", scale);
        j.set("offset", offset);
        return j;
    }
};

class UnitRegistry {
public:
    static const UnitRegistry& instance() {
        static UnitRegistry reg;
        return reg;
    }

    bool lookup(const std::string& sym, Unit& out) const {
        auto it = units_.find(sym);
        if (it == units_.end()) return false;
        out = it->second;
        return true;
    }

    std::vector<Unit> allUnits() const {
        std::vector<Unit> res;
        res.reserve(units_.size());
        for (const auto& kv : units_) res.push_back(kv.second);
        return res;
    }

private:
    std::unordered_map<std::string, Unit> units_;

    UnitRegistry() {
        auto add = [&](const std::string& name, int L, int M, int T, double scale) {
            units_[name] = Unit{{L, M, T}, scale, 0.0, name};
        };

        // Length (L^1)
        add("m",  1, 0, 0, 1.0);
        add("km", 1, 0, 0, 1000.0);
        add("cm", 1, 0, 0, 1e-2);
        add("mm", 1, 0, 0, 1e-3);
        add("ft", 1, 0, 0, 0.3048);
        add("mi", 1, 0, 0, 1609.344);
        add("in", 1, 0, 0, 0.0254);

        // Mass (M^1)
        add("kg", 0, 1, 0, 1.0);
        add("g",  0, 1, 0, 1e-3);
        add("mg", 0, 1, 0, 1e-6);
        add("ug", 0, 1, 0, 1e-9);
        add("lb", 0, 1, 0, 0.45359237);

        // Time (T^1)
        add("s",   0, 0, 1, 1.0);
        add("ms",  0, 0, 1, 1e-3);
        add("min", 0, 0, 1, 60.0);
        add("hr",  0, 0, 1, 3600.0);

        // Volume (L^3)
        add("m3", 3, 0, 0, 1.0);
        add("L",  3, 0, 0, 1e-3);
        add("mL", 3, 0, 0, 1e-6);

        // Derived Force (L^1 M^1 T^-2)
        add("N",   1, 1, -2, 1.0);
        add("kN",  1, 1, -2, 1000.0);
        add("lbf", 1, 1, -2, 4.4482216);

        // Additional useful SI derived units
        add("J",  2, 1, -2, 1.0);
        add("kJ", 2, 1, -2, 1000.0);
        add("W",  2, 1, -3, 1.0);
        add("kW", 2, 1, -3, 1000.0);
        add("Pa", -1, 1, -2, 1.0);

        // Dimensionless
        add("1", 0, 0, 0, 1.0);
    }
};

enum class TypeKind {
    Unknown,
    Error,
    Void,
    Int,
    Bool,
    Float,
    Struct,
    Array
};

struct TypeInfo {
    TypeKind kind = TypeKind::Unknown;
    Unit unit = Unit::dimensionless();
    bool has_explicit_unit = false;
    std::string struct_name;
    std::shared_ptr<TypeInfo> elem_type;
    int array_size = 0;

    static TypeInfo makeVoid() { TypeInfo t; t.kind = TypeKind::Void; return t; }
    static TypeInfo makeInt() { TypeInfo t; t.kind = TypeKind::Int; return t; }
    static TypeInfo makeBool() { TypeInfo t; t.kind = TypeKind::Bool; return t; }
    static TypeInfo makeError() { TypeInfo t; t.kind = TypeKind::Error; return t; }
    static TypeInfo makePlainFloat() {
        TypeInfo t;
        t.kind = TypeKind::Float;
        t.unit = Unit::dimensionless();
        t.has_explicit_unit = false;
        return t;
    }
    static TypeInfo makeFloat(const Unit& u) {
        TypeInfo t;
        t.kind = TypeKind::Float;
        t.unit = u;
        t.has_explicit_unit = !(u.dim.isDimensionless() && u.isScaleEqual(1.0) && u.name == "1");
        return t;
    }
    static TypeInfo makeStruct(const std::string& name) {
        TypeInfo t;
        t.kind = TypeKind::Struct;
        t.struct_name = name;
        return t;
    }
    static TypeInfo makeArray(const TypeInfo& elem, int size) {
        TypeInfo t;
        t.kind = TypeKind::Array;
        t.elem_type = std::make_shared<TypeInfo>(elem);
        t.array_size = size;
        return t;
    }

    bool isError() const { return kind == TypeKind::Error; }
    bool isFloat() const { return kind == TypeKind::Float; }
    bool isInt() const { return kind == TypeKind::Int; }
    bool isBool() const { return kind == TypeKind::Bool; }
    bool isVoid() const { return kind == TypeKind::Void; }
    bool isStruct() const { return kind == TypeKind::Struct; }
    bool isArray() const { return kind == TypeKind::Array; }

    std::string toString() const {
        switch (kind) {
            case TypeKind::Void: return "void";
            case TypeKind::Int: return "int";
            case TypeKind::Bool: return "bool";
            case TypeKind::Float:
                if (!has_explicit_unit && unit.isDimensionless()) return "float";
                return "float<" + unit.name + ">";
            case TypeKind::Struct: return struct_name;
            case TypeKind::Array:
                return (elem_type ? elem_type->toString() : "?") + "[" + std::to_string(array_size) + "]";
            case TypeKind::Error: return "<error>";
            default: return "<unknown>";
        }
    }

    Json toJson() const {
        Json j = Json::object();
        j.set("display", toString());
        switch (kind) {
            case TypeKind::Void: j.set("kind", "void"); break;
            case TypeKind::Int: j.set("kind", "int"); break;
            case TypeKind::Bool: j.set("kind", "bool"); break;
            case TypeKind::Float:
                j.set("kind", "float");
                j.set("unit", unit.toJson());
                break;
            case TypeKind::Struct:
                j.set("kind", "struct");
                j.set("struct_name", struct_name);
                break;
            case TypeKind::Array:
                j.set("kind", "array");
                j.set("size", array_size);
                if (elem_type) j.set("element", elem_type->toJson());
                break;
            default:
                j.set("kind", "unknown");
                break;
        }
        return j;
    }
};

} // namespace unilang
