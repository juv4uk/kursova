// Типи мови. Канонічні екземпляри: типи порівнюються за адресою.
// Вказівники й посилання (наступні кроки) з'являться як Type з pointee,
// створені в арені й закешовані, тож решта коду вже працює з const Type*.
#pragma once

namespace kcc {

enum class TypeKind { Void, Int, Bool };

struct Type {
    TypeKind kind;
    const char* name;
};

inline const Type kVoid{TypeKind::Void, "void"};
inline const Type kInt{TypeKind::Int, "int"};
inline const Type kBool{TypeKind::Bool, "bool"};

inline bool is_scalar(const Type* t) { return t->kind == TypeKind::Int || t->kind == TypeKind::Bool; }

}  // namespace kcc
