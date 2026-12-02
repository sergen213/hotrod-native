// cpTokenizer reimplementation (core/ini.cpp): both delimiter sets, every accessor.
#include "core/ini.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    for (int mode = 0; mode < 2; ++mode) {
        hr::core::Tokenizer t(text, mode ? hr::core::Tokenizer::kSpaceTab : hr::core::Tokenizer::kTab, mode == 1);
        for (std::size_t l = 0; l <= t.lineCount(); ++l)
            for (std::size_t k = 0; k <= t.tokenCount(l); ++k) {
                (void)t.token(l, k);
                (void)t.intToken(l, k);
                (void)t.floatToken(l, k);
                (void)t.hexToken(l, k);
            }
        if (t.lineCount() > 0) {
            const auto key = t.token(0, 0);
            (void)t.find(key);
            (void)t.findAll(key);
            (void)t.value(key);
            (void)t.value(key, 7);
        }
    }
    (void)hr::core::parseIntToken(text);
    (void)hr::core::parseFloatToken(text);
    return 0;
}
