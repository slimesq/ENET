#ifndef ENET_FIXED_STRING_H
#define ENET_FIXED_STRING_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace protocol
{
template <std::size_t Capacity>
void setFixedString(std::array<char, Capacity>& _field, std::string const& _value)
{
    auto const count{_value.copy(_field.data(), _field.size())};
    std::fill(_field.begin() + count, _field.end(), '\0');
}

template <std::size_t Capacity>
std::string getFixedString(std::array<char, Capacity> const& _field)
{
    auto const end{std::find(_field.begin(), _field.end(), '\0')};
    return std::string{_field.begin(), end};
}
}  // namespace protocol

#endif
