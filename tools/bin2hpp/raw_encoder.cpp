#include "raw_encoder.hpp"
#include "constants.hpp"

#include <algorithm>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
    bool isUtf8Continuation(char c)
    {
        return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
    }
}

std::ostream& RawEncoder::header(std::ostream& output) const
{
    output << "#pragma once\n";
    output << "\n";
    output << "#include <string_view>\n";
    output << "#include <string>\n";
    output << "\n";
    output << "static const std::string_view " << name_ << "_data[] = {\n";

    return output;
}

std::ostream& RawEncoder::content(std::ostream& output, std::istream& input) const
{
    std::string const data{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    constexpr std::size_t fragmentWidth = lineWidth - 14;
    constexpr std::size_t elementSize = 1024;

    std::size_t elementStart = 0;
    for (std::size_t i = 0; i != data.size();)
    {
        std::size_t end = std::min({i + fragmentWidth, elementStart + elementSize, data.size()});
        // A cut inside a UTF-8 sequence leaves an invalid encoding in both literals, which compilers warn about.
        while (end != data.size() && end - i > 1 && isUtf8Continuation(data[end]))
            --end;
        output << "\tR\"NUI(";
        output.write(data.data() + i, static_cast<std::streamsize>(end - i));
        output << ")NUI\"\n";
        i = end;
        // Less room than the longest UTF-8 sequence left: the element was cut, start a new one.
        if (elementStart + elementSize - i < 4 || i == data.size())
        {
            output << "\t,\n";
            elementStart = i;
        }
    }
    return output;
}

std::ostream& RawEncoder::index(std::ostream& output) const
{
    output << "};\n\n";
    output << "static std::string " << name_ << "()\n";
    output << "{\n";
    output << "\tstatic std::string memo;\n";
    output << "\tif(!memo.empty())\n";
    output << "\t\treturn memo;\n";
    output << "\tfor (std::size_t i = 0; i != sizeof(" << name_ << "_data) / sizeof(std::string_view)"
           << "; ++i) {\n";
    output << "\t\tmemo += " << name_ << "_data[i];\n";
    output << "\t}\n";
    output << "\treturn memo;\n";
    output << "}\n";

    return output;
}