#include "types.hpp"

namespace kcc {

namespace {

// "[2][3]" для int[2][3]
std::string dims(const Type* t) {
    std::string s;
    for (; is_array(t); t = t->pointee) s += "[" + std::to_string(t->count) + "]";
    return s;
}

}  // namespace

std::string type_name(const Type* t) {
    switch (t->kind) {
        case TypeKind::Void: return t->is_const ? "const void" : "void";
        case TypeKind::Int: return t->is_const ? "const int" : "int";
        case TypeKind::UInt: return t->is_const ? "const unsigned" : "unsigned";
        case TypeKind::Bool: return t->is_const ? "const bool" : "bool";
        case TypeKind::Char: return t->is_const ? "const char" : "char";
        case TypeKind::Nullptr: return "std::nullptr_t";
        case TypeKind::Pointer:
            if (is_array(t->pointee))  // int (*)[3]
                return type_name(array_base(t->pointee)) + (t->is_const ? " (* const)" : " (*)") + dims(t->pointee);
            return type_name(t->pointee) + (t->is_const ? "* const" : "*");
        case TypeKind::Array: return type_name(array_base(t)) + dims(t);
        case TypeKind::Struct: return (t->is_const ? "const " : "") + std::string(t->record->name);
        case TypeKind::Enum: return (t->is_const ? "const " : "") + std::string(t->enumeration->name);
        case TypeKind::Reference: return type_name(t->pointee) + "&";
    }
    return "?";
}

const Type* TypeTable::get(TypeKind kind, const Type* pointee, bool is_const, std::uint32_t count,
                           const StructInfo* record, const EnumInfo* enumeration) {
    if (!pointee && !is_const && !record && !enumeration) {
        switch (kind) {
            case TypeKind::Void: return &kVoid;
            case TypeKind::Int: return &kInt;
            case TypeKind::UInt: return &kUInt;
            case TypeKind::Bool: return &kBool;
            case TypeKind::Char: return &kChar;
            case TypeKind::Nullptr: return &kNullptr;
            default: break;
        }
    }
    auto key = std::make_tuple(static_cast<int>(kind), pointee, is_const, count, record, enumeration);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    const Type* t = arena_.make<Type>(Type{kind, pointee, is_const, count, record, enumeration});
    cache_.emplace(key, t);
    return t;
}

const Type* TypeTable::with_const(const Type* t, bool c) {
    if (is_array(t)) return array_of(with_const(t->pointee, c), t->count);  // const масиву — це const елементів
    if (t->is_const == c || is_ref(t) || is_nullptr(t)) return t;
    return get(t->kind, t->pointee, c, t->count, t->record, t->enumeration);
}

const Type* TypeTable::pointer_to(const Type* pointee, bool is_const) {
    return get(TypeKind::Pointer, pointee, is_const);
}

const Type* TypeTable::reference_to(const Type* referent) { return get(TypeKind::Reference, referent, false); }

}  // namespace kcc

namespace kcc {

const Type* TypeTable::array_of(const Type* elem, std::uint32_t count) { return get(TypeKind::Array, elem, false, count); }

const Type* TypeTable::enum_type(const EnumInfo* info, bool is_const) {
    return get(TypeKind::Enum, nullptr, is_const, 0, nullptr, info);
}

const Type* TypeTable::struct_type(const StructInfo* record, bool is_const) {
    return get(TypeKind::Struct, nullptr, is_const, 0, record);
}

}  // namespace kcc
