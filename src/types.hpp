// Типи мови. Канонічні екземпляри: два однакові типи — це одна адреса,
// тож порівнюємо типи як вказівники. Базові int/bool/void — статичні,
// а вказівники, посилання, масиви й const-варіанти TypeTable створює
// в арені компіляції і кешує.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>

#include "chunk_arena.hpp"

namespace kcc {

enum class TypeKind { Void, Int, Bool, Nullptr, Pointer, Reference, Array };

struct Type {
    TypeKind kind;
    const Type* pointee;  // для Pointer і Reference; для Array — тип елемента
    bool is_const;        // const на верхньому рівні цього типу (у масиву — у елемента)
    std::uint32_t count = 0;  // кількість елементів масиву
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
inline bool is_array(const Type* t) { return t->kind == TypeKind::Array; }
inline bool is_arith(const Type* t) { return is_int(t) || is_bool(t); }

// Тип найглибшого елемента: для int[2][3] — int.
inline const Type* array_base(const Type* t) {
    while (is_array(t)) t = t->pointee;
    return t;
}

// Розмір у лінійній пам'яті wasm32: int і вказівник — 4 байти, bool — 1,
// масив — елементи впритул. Вирівнювання масиву — як у його елемента.
inline std::uint32_t size_of(const Type* t) {
    if (is_array(t)) return t->count * size_of(t->pointee);
    return is_bool(t) ? 1 : 4;
}
inline std::uint32_t align_of(const Type* t) { return is_bool(array_base(t)) ? 1 : 4; }

std::string type_name(const Type* t);

class TypeTable {
public:
    explicit TypeTable(ChunkArena& arena) : arena_(arena) {}

    const Type* with_const(const Type* t, bool c);
    const Type* unqualified(const Type* t) { return with_const(t, false); }
    const Type* pointer_to(const Type* pointee, bool is_const = false);
    const Type* reference_to(const Type* referent);
    const Type* array_of(const Type* elem, std::uint32_t count);

private:
    const Type* get(TypeKind kind, const Type* pointee, bool is_const, std::uint32_t count = 0);

    ChunkArena& arena_;
    std::map<std::tuple<int, const Type*, bool, std::uint32_t>, const Type*> cache_;
};

}  // namespace kcc
