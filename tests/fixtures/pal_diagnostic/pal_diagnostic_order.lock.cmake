# Commit-order evidence for the frozen PAL diagnostic expectations.
#
# The published mirror is a fresh-history snapshot: a clone contains one commit
# per publish, not the local development history. Order is therefore proven two
# ways. On a full-history tree the guard re-derives each recorded add-commit from
# git, refuses a value that does not match, and requires the expectations
# add-commit to be an ancestor of the guest add-commit. On a historyless tree it
# proves the same claim from the pinned digest pair: the guest source carries a
# trailing FROZEN-EXPECTATIONS-SHA256 marker equal to the pinned expectations
# digest, so the frozen guest bytes commit to the frozen header content. When the
# recorded commits are absent the guard reports
# PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE and PAL_DIAGNOSTIC_ORDER_DIGEST_PROOF_OK;
# it never passes silently, and a substituted digest pair is refused with
# PAL_DIAGNOSTIC_ORDER_DIGEST in either tree.
#
# The expectations header was added before the guest. Keep this file and
# tests/fixtures/PROVENANCE.md in sync.
set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT
  "a6e730e0c93a971e5f7b35fc0e642065fa78c159")
set(TWX_PAL_DIAG_GUEST_COMMIT
  "c2d55e5ab6901678ad50943daac9232eae56963b")
