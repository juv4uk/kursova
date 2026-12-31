#include "types.hpp"

namespace kcc {

std::string type_name(const Type* t) {
    switch (t->kind) {
        case TypeKind::Void: return t->is_const ? "const void" : "void";
        case TypeKind::Int: return t->is_const ? "const int" : "int";
        case TypeKind::Bool: return t->is_const ? "const bool" : "bool";
        case TypeKind::Nullptr: return "std::nullptr_t";
        case TypeKind::Pointer: return type_name(t->pointee) + (t->is_const ? "* const" : "*");
        case TypeKind::Reference: return type_name(t->pointee) + "&";
    }
    return "?";
}

const Type* TypeTable::get(TypeKind kind, const Type* pointee, bool is_const) {
    if (!pointee && !is_const) {
        switch (kind) {
            case TypeKind::Void: return &kVoid;
            case TypeKind::Int: return &kInt;
            case TypeKind::Bool: return &kBool;
            case TypeKind::Nullptr: return &kNullptr;
            default: break;
        }
    }
    auto key = std::make_tuple(static_cast<int>(kind), pointee, is_const);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    const Type* t = arena_.make<Type>(Type{kind, pointee, is_const});
    cache_.emplace(key, t);
    return t;
}

const Type* TypeTable::with_const(const Type* t, bool c) {
    if (t->is_const == c || is_ref(t) || is_nullptr(t)) return t;
    return get(t->kind, t->pointee, c);
}

const Type* TypeTable::pointer_to(const Type* pointee, bool is_const) {
    return get(TypeKind::Pointer, pointee, is_const);
}

const Type* TypeTable::reference_to(const Type* referent) { return get(TypeKind::Reference, referent, false); }

}  // namespace kcc
