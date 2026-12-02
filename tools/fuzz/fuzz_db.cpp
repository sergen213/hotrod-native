// Thumbs.db (OLE2 compound file) reader (formats/db.cpp).
#include "formats/db.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::string err;
    (void)hr::formats::db::parseThumbsDb(hr::fuzz::bytes(data, size), err);
    return 0;
}
