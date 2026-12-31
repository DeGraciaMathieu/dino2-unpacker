#include "Script.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace {

constexpr std::size_t HEADER = 0x1c;
constexpr int IMMEDIATE = 0, CONSTANT = 6; // where the value of an operand comes from
constexpr int LAST_FUNCTION = 0x59;
constexpr std::uint16_t END_OF_TEXT = 0xf000;

std::size_t sizeOf(int operation) {
    switch (operation) {
    case Script::Load:
    case Script::Store:
    case Script::Compute: return 6;
    case Script::Push:
    case Script::Pop:
    case Script::Jump:
    case Script::Call: return 4;
    default: return 2;
    }
}

std::string letter(std::uint16_t code) {
    switch (code) {
    case 0: return " ";
    case 3: return ",";
    case 4:
    case 5: return ".";
    case 7: return "...";
    case 8:
    case 9: return "\"";
    case 0x4000: // new line
    case 0x5000: return "\n"; // new page
    default: break;
    }
    if (code > 0x20 && code < 0x7f) return std::string(1, static_cast<char>(code));
    if (code >= 0x8000 && code < 0x8006) return "[" + std::to_string(code - 0x7fff) + "] "; // choice
    return ""; // pauses, questions and colours
}

std::string trim(const std::string& text) {
    const auto blank = [](unsigned char c) { return std::isspace(c); };
    const auto first = std::find_if_not(text.begin(), text.end(), blank);
    const auto last = std::find_if_not(text.rbegin(), text.rend(), blank).base();
    return first < last ? std::string(first, last) : std::string();
}

} // namespace

std::optional<Script> Script::parse(const Bytes& section) {
    if (section.size() < HEADER + 4) return std::nullopt;
    const std::size_t constantCount = readU16(section, 0), size = readU32(section, 12);
    if (size < 4 || size > section.size() - HEADER || constantCount * 4 > section.size() - HEADER - size) {
        return std::nullopt;
    }

    Script script;
    for (std::size_t i = 0; i < constantCount; ++i) script.constants.push_back(readU32(section, HEADER + size + i * 4));

    // The list of functions stops where the first one starts.
    std::size_t end = size;
    for (std::size_t offset = 0; offset + 4 <= end; offset += 4) {
        const std::uint32_t function = readU32(section, HEADER + offset);
        if (function >= size) return std::nullopt;
        script.functions.push_back(function);
        end = std::min<std::size_t>(end, function);
    }
    for (std::uint32_t function : script.functions) {
        if (!script.follow(section, function, size)) return std::nullopt;
    }
    script.findCalls();
    script.findTexts(section, size);
    return script;
}

bool Script::follow(const Bytes& section, std::size_t start, std::size_t size) {
    std::vector<std::size_t> branches{start};
    while (!branches.empty()) {
        std::size_t offset = branches.back();
        branches.pop_back();
        while (code.find(offset) == code.end()) {
            if (offset + 2 > size) return false;
            const std::uint16_t word = readU16(section, HEADER + offset);
            Instruction instruction{word & 0xff, word >> 8, {}, sizeOf(word & 0xff)};
            if (instruction.operation == 0 || instruction.operation > LAST_FUNCTION) return false;
            if (offset + instruction.size > size) return false;
            for (std::size_t i = 2; i < instruction.size; i += 2) {
                instruction.operands.push_back(readS16(section, HEADER + offset + i));
            }
            code[offset] = instruction;

            if (instruction.operation == Return) break;
            if (instruction.operation == Jump) {
                const long target = static_cast<long>(offset) + instruction.operands[0];
                if (target < 0) return false;
                branches.push_back(static_cast<std::size_t>(target));
                if (instruction.variant == 0) break; // no condition
            }
            offset += instruction.size;
        }
    }
    return true;
}

void Script::findCalls() {
    // The arguments are pushed just before, and removed just after.
    std::vector<std::optional<std::uint32_t>> stack;
    for (auto it = code.begin(); it != code.end(); ++it) {
        const Instruction& instruction = it->second;
        const auto next = std::next(it);
        if (instruction.operation == Push) {
            const auto operand = static_cast<std::uint16_t>(instruction.operands[0]);
            if (instruction.variant == IMMEDIATE) stack.push_back(operand);
            else if (instruction.variant == CONSTANT && operand < constants.size()) stack.push_back(constants[operand]);
            else stack.push_back(std::nullopt);
        } else if (instruction.operation == Compute && instruction.variant == 0 &&
                   (instruction.operands[0] & 0xff) == 0xff) {
            const std::size_t removed = static_cast<std::uint16_t>(instruction.operands[1]);
            stack.resize(stack.size() - std::min(removed, stack.size()));
        } else if (instruction.operation > Call) {
            std::size_t count = 0;
            if (next != code.end() && next->second.operation == Compute && (next->second.operands[0] & 0xff) == 0xff) {
                count = std::min<std::size_t>(static_cast<std::uint16_t>(next->second.operands[1]), stack.size());
            }
            calls.push_back({instruction.operation, {stack.end() - static_cast<std::ptrdiff_t>(count), stack.end()}});
        } else if (instruction.operation == Return) {
            stack.clear();
        }
    }
}

void Script::findTexts(const Bytes& section, std::size_t size) {
    // The constants are the only way to reach a text.
    std::set<std::uint32_t> used;
    for (const auto& [offset, instruction] : code) {
        if (instruction.operation != Push || instruction.variant != CONSTANT) continue;
        const auto index = static_cast<std::uint16_t>(instruction.operands[0]);
        if (index < constants.size()) used.insert(constants[index]);
    }

    const auto& last = *code.rbegin();
    std::size_t start = last.first + last.second.size;
    std::string text;
    for (std::size_t offset = start; offset + 2 <= size; offset += 2) {
        const std::uint16_t value = readU16(section, HEADER + offset);
        if (value != END_OF_TEXT) {
            text += letter(value);
            continue;
        }
        text = trim(text);
        const auto letters = std::count_if(text.begin(), text.end(), [](unsigned char c) { return std::isalpha(c); });
        if (letters > 1) {
            const auto reference = used.lower_bound(static_cast<std::uint32_t>(start));
            texts.push_back({text, reference != used.end() && *reference <= offset});
        }
        text.clear();
        start = offset + 2;
    }
}

std::vector<int> Script::cameras() const {
    std::set<int> result;
    bool computed = false;
    for (const GameCall& call : calls) {
        if (call.function != SetCamera || call.arguments.empty()) continue;
        if (!call.arguments[0]) computed = true;
        else if (*call.arguments[0] < 0x100) result.insert(static_cast<int>(*call.arguments[0]));
    }
    if (computed) {
        // The number comes from a register: keep every number put in one.
        for (const auto& [offset, instruction] : code) {
            if (instruction.operation == Load && (instruction.operands[0] & 0xff) == IMMEDIATE &&
                instruction.operands[1] >= 0 && instruction.operands[1] < 0x100) {
                result.insert(instruction.operands[1]);
            }
        }
    }
    return {result.begin(), result.end()};
}
