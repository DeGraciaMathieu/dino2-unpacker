#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "../archive/Bytes.h"

/**
 * Scripts and texts of a stage, from the section 5 of the ST*.DAT files.
 *
 * They are small programs for a stack machine. An instruction is a 16-bit
 * word, with the operation in its low byte, and its operands. Operations up to
 * 8 are the language itself, the others are functions of the game.
 */
class Script {
public:
    enum Operation {
        Load = 1,
        Store = 2,
        Compute = 3,
        Return = 4,
        Push = 5,
        Pop = 6,
        Jump = 7,
        Call = 8,
        ShowText = 0x11,
        Door = 0x30,
        TextArea = 0x32,
        Speak = 0x42,
        SetCamera = 0x4a,
    };

    struct Instruction {
        int operation, variant;
        std::vector<int> operands; ///< signed
        std::size_t size;
    };

    /// Function of the game called by the script. An argument is missing when
    /// it is only known while playing.
    struct GameCall {
        int function;
        std::vector<std::optional<std::uint32_t>> arguments;
    };

    struct Text {
        std::string text; ///< a line break or a new page of the game is a new line
        bool shown;       ///< whether something in the script refers to it
    };

    std::vector<std::uint32_t> functions; ///< offset of each one
    std::vector<std::uint32_t> constants;
    std::map<std::size_t, Instruction> code; ///< by offset, only what can be reached
    std::vector<GameCall> calls;
    std::vector<Text> texts;

    static std::optional<Script> parse(const Bytes& section);

    /// Every camera the script can show.
    std::vector<int> cameras() const;

private:
    bool follow(const Bytes& section, std::size_t start, std::size_t size);
    void findCalls();
    void findTexts(const Bytes& section, std::size_t size);
};
