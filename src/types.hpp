// Типи мови. Канонічні екземпляри: два однакові типи — це одна адреса,
// тож порівнюємо типи як вказівники. Базові int/bool/void — статичні,
// а вказівники, посилання й const-варіанти TypeTable створює в арені
// компіляції і кешує.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>

#include "chunk_arena.hpp"

namespace kcc {

enum class TypeKind { Void, Int, Bool, Nullptr, Pointer, Reference };

struct Type {
    TypeKind kind;
    const Type* pointee;  // для Pointer і Reference
    bool is_const;        // const на верхньому рівні цього типу
};

inline const Type kVoid{TypeKind::Void, nullptr, false};
inline const Type kInt{TypeKind::Int, nullptr, false};
inline const Type kBool{TypeKind::Bool, nullptr, false};
inline const Type kNullptr{TypeKind::Nullptr, nullptr, false};

inline bool is_void(const Type* t) { return t->kind == TypeKind::Void; }
inline bool is_int(const Type* t) { return t->kind == TypeKind::Int; }
inline bool is_bool(const Type* t) { return t->kind == TypeKind::Bool; }
inline bool is_pointer(const Type* t) { return t->kind == TypeKind::Pointer; }
inline bool is_ref(const Type* t) { return t->kind == TypeKind::Reference; }
inline bool is_nullptr(const Type* t) { return t->kind == TypeKind::Nullptr; }
inline bool is_arith(const Type* t) { return is_int(t) || is_bool(t); }

// Розмір у лінійній пам'яті wasm32: int і вказівник — 4 байти, bool — 1.
inline std::uint32_t size_of(const Type* t) { return is_bool(t) ? 1 : 4; }

std::string type_name(const Type* t);

class TypeTable {
public:
    explicit TypeTable(ChunkArena& arena) : arena_(arena) {}

    const Type* with_const(const Type* t, bool c);
    const Type* unqualified(const Type* t) { return with_const(t, false); }
    const Type* pointer_to(const Type* pointee, bool is_const = false);
    const Type* reference_to(const Type* referent);

private:
    const Type* get(TypeKind kind, const Type* pointee, bool is_const);

    ChunkArena& arena_;
    std::map<std::tuple<int, const Type*, bool>, const Type*> cache_;
};

}  // namespace kcc
