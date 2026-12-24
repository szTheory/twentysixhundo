# Fixed inputs and tool identity for the project-authored PAL diagnostic.
# The output digests identify the assembled bytes; they are not expected
# behavior. Expected behavior comes only from the committed expectations
# header and the cited public standards.
set(TWX_PAL_DIAG_ADMISSION_DASM_VERSION "2.20.18")
set(TWX_PAL_DIAG_ADMISSION_DASM_SOURCE_REVISION "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946")
set(TWX_PAL_DIAG_ADMISSION_DASM_ARCHIVE_SHA256 "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
set(TWX_PAL_DIAG_IMAGE_SIZE 4096)

# These hashes bind the rights-reviewed sources, the frozen expectations
# header, the tool provisioner and the expectations and layout verifiers.
set(TWX_PAL_DIAG_INPUT_ASM_SHA256 "4a43d055c8c2ea8bfcc56875210db0ed171dffb534d7fd2325b7fbf5058c2961")
set(TWX_PAL_DIAG_INPUT_REGS_SHA256 "dee9a54c3f5cd55d6a2497226ada4c16f8fc140b7e77967f02574958386e0280")
set(TWX_PAL_DIAG_INPUT_NOTICE_SHA256 "f41fbe80a68e4aed6437e7d535fca961540483a12c1ea085ade298449424ee3c")
set(TWX_PAL_DIAG_EXPECTATIONS_SHA256 "4132590ea90abcb0645a2219cee32373592277c2084c869deaa056df801df655")
set(TWX_PAL_DIAG_SCRIPT_SHA256_PROVISIONER "830b737c9a832e439c0e53e9144acc0d04fdbf957d0de0661e66b295d8cf1ff3")
set(TWX_PAL_DIAG_SCRIPT_SHA256_EXPECTATIONS_VERIFIER "568f289449025d6a983141d69e9ed92d0ecef3d7bebf9291dd3afafba1d1db31")
set(TWX_PAL_DIAG_SCRIPT_SHA256_LAYOUT_VERIFIER "26671ae7127d94a3787c47e9fad81da357f48e36483b42c78fa71ffb78be7347")

# The output digests are build output recorded from two clean assemblies that
# agree; they are not expected behavior. The builder re-assembles twice on every
# run, compares the two images, listings and symbol files, then compares each
# digest here. A disagreement fails closed rather than refreshing a pin.
set(TWX_PAL_DIAG_PIN_IMAGE_SHA256 "30d3175ad5e0af9a2615601fe8a4c27de2b19756882479c917b3a8f4ca526130")
set(TWX_PAL_DIAG_PIN_LISTING_SHA256 "feb02bf3eb5ed4814055f2e8c1901c1d895327e0b7ab618ff93b4ddee6029dbc")
set(TWX_PAL_DIAG_PIN_SYMBOL_SHA256 "64aa430898988def0dd747c95b20b4f77f89f47dd10a40377a1db42063b3b20e")
