# Commit-order evidence for the frozen PAL diagnostic expectations.
#
# The published mirror is a fresh-history snapshot: a clone contains one commit
# per publish, not the local development history. These recorded add-commits are
# evidence only when they are present in the clone; the order guard re-derives
# each add-commit from git and refuses a value that does not match, so a
# hand-written sha cannot satisfy it. When the history is absent the guard
# reports PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE and still verifies the pinned
# expectations digest; it never passes silently.
#
# The expectations header was added before the guest. Keep this file and
# tests/fixtures/PROVENANCE.md in sync.
set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT
  "a6e730e0c93a971e5f7b35fc0e642065fa78c159")
set(TWX_PAL_DIAG_GUEST_COMMIT
  "c2d55e5ab6901678ad50943daac9232eae56963b")
