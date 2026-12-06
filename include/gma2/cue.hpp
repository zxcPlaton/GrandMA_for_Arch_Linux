#pragma once
#include "gma2/container.hpp"
#include "gma2/record.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gma2 {

// What we can prove about a DB_CUE / DB_SEQUENCE object today.
struct NamedObject {
    std::uint32_t class_id = 0;
    std::size_t header_offset = 0;
    std::optional<std::string> name;
};

// Reads the object's `name` property.
//
// The offset is not guessed: for DB_SEQUENCE (class 93) the recovered property
// schema says property 0 is `name`, a string. The MA string grammar
// (gma2onpc.exe 140339300) then locates it at payload + 20 for legacy records.
// DB_CUE (class 95) has no recovered schema, but resolves at the same offset,
// so the rule is applied to it only because it was proven on a class we know.
//
// Returns nullopt when the bytes do not form a valid MA string, instead of
// returning junk: a wrong offset must look wrong, not plausible.
[[nodiscard]] std::optional<std::string> read_object_name(const Container& container,
                                                          const RootRecord& record);

// Convenience: every object of one class in the show tree.
[[nodiscard]] std::vector<NamedObject> collect_named(const Container& container,
                                                     std::uint32_t class_id);

} // namespace gma2
