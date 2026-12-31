// Типи мови. Канонічні екземпляри: два однакові типи — це одна адреса,
// тож порівнюємо типи як вказівники. Базові int/bool/void — статичні,
// а вказівники, посилання, масиви й const-варіанти TypeTable створює
// в арені компіляції і кешує.
#pragma once

#include <cstdint>
#include <map>
#include <string_view>
#include <string>
#include <tuple>

#include "chunk_arena.hpp"

namespace kcc {

enum class TypeKind { Void, Int, UInt, Bool, Char, Nullptr, Pointer, Reference, Array, Struct, Enum };

struct Type;

// Поле структури: зміщення від її початку вже пораховане з вирівнюванням.
struct Field {
    std::string_view name;
    const Type* type;
    std::uint32_t offset;
};

// Опис структури. Поки complete == false, тип неповний: на нього можна
// вказувати (struct Node; Node* next;), але не можна створити об'єкт.
struct StructInfo {
    std::string_view name;
    Span<Field> fields;
    std::uint32_t size = 0;
    std::uint32_t align = 1;
    bool complete = false;
};

// Перелік: enum Kind { A, B = 5, C }; — окремий тип, що зберігається як int.
struct EnumInfo {
    std::string_view name;
};

struct Type {
    TypeKind kind;
    const Type* pointee;  // для Pointer і Reference; для Array — тип елемента
    bool is_const;        // const на верхньому рівні цього типу (у масиву — у елемента)
    std::uint32_t count = 0;  // кількість елементів масиву
    const StructInfo* record = nullptr;  // для Struct
    const EnumInfo* enumeration = nullptr;  // для Enum
};

inline const Type kVoid{TypeKind::Void, nullptr, false};
inline const Type kInt{TypeKind::Int, nullptr, false};
inline const Type kUInt{TypeKind::UInt, nullptr, false};
inline const Type kBool{TypeKind::Bool, nullptr, false};
inline const Type kChar{TypeKind::Char, nullptr, false};
inline const Type kNullptr{TypeKind::Nullptr, nullptr, false};

inline bool is_void(const Type* t) { return t->kind == TypeKind::Void; }
inline bool is_int(const Type* t) { return t->kind == TypeKind::Int; }
inline bool is_uint(const Type* t) { return t->kind == TypeKind::UInt; }
inline bool is_bool(const Type* t) { return t->kind == TypeKind::Bool; }
inline bool is_char(const Type* t) { return t->kind == TypeKind::Char; }
inline bool is_pointer(const Type* t) { return t->kind == TypeKind::Pointer; }
inline bool is_ref(const Type* t) { return t->kind == TypeKind::Reference; }
inline bool is_nullptr(const Type* t) { return t->kind == TypeKind::Nullptr; }
inline bool is_array(const Type* t) { return t->kind == TypeKind::Array; }
inline bool is_struct(const Type* t) { return t->kind == TypeKind::Struct; }
inline bool is_aggregate(const Type* t) { return is_array(t) || is_struct(t); }
inline bool is_enum(const Type* t) { return t->kind == TypeKind::Enum; }
// Цілі типи в арифметиці й порівняннях (enum тут стає int, як у C++).
inline bool is_arith(const Type* t) { return is_int(t) || is_uint(t) || is_bool(t) || is_char(t) || is_enum(t); }

// Тип найглибшого елемента: для int[2][3] — int.
inline const Type* array_base(const Type* t) {
    while (is_array(t)) t = t->pointee;
    return t;
}

// Розмір у лінійній пам'яті wasm32: int і вказівник — 4 байти, bool — 1,
// char — 1 (зі знаком, як у g++ на x86), масив — елементи впритул. Вирівнювання масиву — як у його елемента.
inline std::uint32_t size_of(const Type* t) {
    if (is_array(t)) return t->count * size_of(t->pointee);
    if (is_struct(t)) return t->record->size;
    return is_bool(t) || is_char(t) ? 1 : 4;
}
inline std::uint32_t align_of(const Type* t) {
    t = array_base(t);
    if (is_struct(t)) return t->record->align;
    return is_bool(t) || is_char(t) ? 1 : 4;
}

std::string type_name(const Type* t);

class TypeTable {
public:
    explicit TypeTable(ChunkArena& arena) : arena_(arena) {}

    const Type* with_const(const Type* t, bool c);
    const Type* unqualified(const Type* t) { return with_const(t, false); }
    const Type* pointer_to(const Type* pointee, bool is_const = false);
    const Type* reference_to(const Type* referent);
    const Type* array_of(const Type* elem, std::uint32_t count);
    const Type* struct_type(const StructInfo* record, bool is_const = false);
    const Type* enum_type(const EnumInfo* info, bool is_const = false);

private:
    const Type* get(TypeKind kind, const Type* pointee, bool is_const, std::uint32_t count = 0,
                    const StructInfo* record = nullptr, const EnumInfo* enumeration = nullptr);

    ChunkArena& arena_;
    std::map<std::tuple<int, const Type*, bool, std::uint32_t, const StructInfo*, const EnumInfo*>, const Type*> cache_;
};

}  // namespace kcc
