# Detected Patterns — Reconciliation Run
# Executed: 2026-06-08T14:41 (local) / 2026-06-08T17:41Z (UTC)

## Pattern 1 — Recommended Commands Treated as Executed

**Found in**: `20260607-firmware-known-wifi-networks-and-ip-payload/commands.md`

Section "Build Commands (Not Executed - PlatformIO Not in PATH)" contains `pio test -e native` and `pio run` marked as NOT executed. The checker correctly classified these as `NOT_EXECUTED_COMMAND`, not `EXECUTED_COMMAND`.

Additionally, `git status --short` and `git diff --check` had result lines "(To be executed before final commit)" — explicitly meaning they were never run. The checker detected this pattern via the "To be executed" regex.

**Rule triggered**: Rule 4 — Recommended commands not counted as executed.

**Severity**: INFO (executed commands were also present — 3 executed blocks detected).

---

## Pattern 2 — Hardware/Runtime Language Without Execution Evidence

**Found in**: `20260607-firmware-known-wifi-networks-and-ip-payload/validation-results.md`

Text contains references matched against `HARDWARE_CLAIM_PATTERNS` and `RUNTIME_CLAIM_PATTERNS`, while the manifest declares `physicalE2eExecuted: false` and `runtimeValidationExecuted: false`.

**Rule triggered**: Rule 7 — Claim separation.

**Severity**: BLOCKER (advisory reported, exit 0).

---

## Pattern 3 — Missing manifest.json in Physical Validation Runs

**Found via**: `--changed-only` git detection

Two runs — `20260531-2117-firmware-approval-review-physical` and `20260531-2137-firmware-approval-review-physical` — appear in git's untracked/changed list but have no `manifest.json`.

**Rule triggered**: Missing manifest (pre-rule).

**Severity**: BLOCKER (advisory).

---

## Pattern 4 — Schema Field Absent in Legacy Run

**Found in**: `20260607-firmware-known-wifi-networks-and-ip-payload/manifest.json`

Missing `qualityGatesSkipped` field. Since this is not the new run created by this frente, it is classified as WARNING (not BLOCKER).

**Rule triggered**: Schema validation.

**Severity**: WARNING.

---

## Pattern 5 — INTERRUPTED_GATE_USER_INTERRUPTION (this run)

**Found in**: `20260607-quality-gate-evidence-enforcement/` — detected by `--changed-only`

The `--changed-only` check matched interruption-pattern text within this run's evidence files.
The word "KeyboardInterrupt" appears in `test-results.md` as part of documenting test case TC-06.
This is text describing a TEST CASE scenario, not an actual interruption of this run.

**Rule triggered**: Interruption detection heuristic.

**Severity**: BLOCKER (advisory, exit 0) — documented as advisory false positive caused by test documentation language.

---

## Patterns NOT Found in the Checked Runs

- `MANIFEST_EVIDENCE_CONFLICT` (manifest vs test-results discrepancy): not present in real checked runs
- Backend gate missing with `backendCodeChanged: true`: not applicable
- `TestBackendChangedWithoutMaven`: fixture-only scenario, not triggered in real runs

---

## Fixture Classification

All `tests/fixtures/evidence/quality-gate-evidence/*` directories:
- **FIXTURES** — used exclusively by `test_check_quality_gate_evidence.py`
- `runId: good-passed-run` identifies fixture, not real P0 evidence
- NOT cited as evidence of the P0 enforcement run execution
