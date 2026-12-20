#!/usr/bin/env python3
"""
check_quality_gate_evidence.py
================================
P0 — Quality Gate Evidence Enforcement (advisory mode).

Validates the consistency between:
  - declared final status
  - scope and manifest fields
  - files altered
  - commands actually executed (vs. recommended/expected)
  - test results
  - evidence files
  - non-claims
  - mandatory quality gates per change type

CLI
---
  Validate one run:
    py -3 scripts/quality/check_quality_gate_evidence.py --run docs/evidence/runs/<run-dir>

  Validate changed runs (tracked/staged/untracked):
    py -3 scripts/quality/check_quality_gate_evidence.py --changed-only

  Advisory mode (exit 0 even with blockers):
    py -3 scripts/quality/check_quality_gate_evidence.py --changed-only --advisory

  JSON output:
    py -3 scripts/quality/check_quality_gate_evidence.py --run ... --advisory --json-out path/to/out.json

Exit codes (normal mode):
  0 = no blockers
  1 = blockers found
  2 = critical usage/schema/parsing error

Exit codes (advisory mode):
  0 = script ran correctly (regardless of blockers)
  2 = critical usage/schema/parsing error
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from dataclasses import dataclass, field
from enum import Enum
from pathlib import Path
from typing import List, Optional

# ---------------------------------------------------------------------------
# Constants & Enums
# ---------------------------------------------------------------------------

SCHEMA_VERSION = 1

# Status terms that indicate a "clean" (fully validated) claim
CLEAN_STATUS_TERMS = frozenset(
    [
        "PASSED",
        "VALIDATED",
        "READY",
        "READY_FOR_PR",
        "READY_FOR_REVIEW",
        "MERGED",
        "APPROVED",
        "SUCCESS",
        "COMPLETE",
        "COMPLETE",
        "OK",
    ]
)

# Status terms that are acceptable WITHOUT full gate execution
PENDING_STATUS_TERMS = frozenset(
    [
        "PENDING_VALIDATION",
        "PENDING_TEST",
        "CODE_ONLY",
        "IMPLEMENTED_WITH_WARNINGS",
        "IMPLEMENTED_PENDING",
        "BLOCKED",
        "NOT_READY",
    ]
)

# Section headers that indicate commands are NOT executed
RECOMMENDED_SECTION_PATTERNS = [
    re.compile(r"recommended", re.IGNORECASE),
    re.compile(r"not\s+executed", re.IGNORECASE),
    re.compile(r"expected\s+result", re.IGNORECASE),
    re.compile(r"next\s+step", re.IGNORECASE),
    re.compile(r"suggested", re.IGNORECASE),
    re.compile(r"runtime\s+validation\s+command", re.IGNORECASE),
    re.compile(r"future\s+validation", re.IGNORECASE),
    re.compile(r"pending\s+validation", re.IGNORECASE),
]

# Patterns indicating an actual exit code was documented
EXIT_CODE_PATTERNS = [
    re.compile(r"exit[_\s]code[:\s=]+(\d+)", re.IGNORECASE),
    re.compile(r"\bexitcode[:\s=]+(\d+)", re.IGNORECASE),
    re.compile(r"\bexit:\s*(\d+)", re.IGNORECASE),
]

# ---------------------------------------------------------------------------
# Affirmative interruption patterns — ACTUAL execution failure (not documentation)
# ---------------------------------------------------------------------------

# These indicate a real gate was interrupted during execution.
INTERRUPTION_AFFIRMATIVE_PATTERNS = [
    re.compile(r"FAILED\s*\(KeyboardInterrupt\)", re.IGNORECASE),
    re.compile(r"Result[:\s]+INTERRUPTED", re.IGNORECASE),
    re.compile(r"Status[:\s]+INCOMPLETE", re.IGNORECASE),
    re.compile(r"Gate\s+was\s+interrupted", re.IGNORECASE),
    re.compile(r"Command\s+aborted", re.IGNORECASE),
    re.compile(r"Timeout\s+while\s+executing", re.IGNORECASE),
    re.compile(r"exit[_\s]code[:\s=]+[1-9]", re.IGNORECASE),
    re.compile(r"Exit\s+code[:\s=]+[1-9]", re.IGNORECASE),
    re.compile(r"Traceback.*KeyboardInterrupt", re.IGNORECASE | re.DOTALL),
    re.compile(r"\baborting\b", re.IGNORECASE),
    re.compile(r"\bkilled\b", re.IGNORECASE),
]

# These indicate the interruption word is in documentation/test/fixture context.
# Lines matching these are suppressed and do NOT trigger a blocker.
# IMPORTANT: Patterns must be specific enough to NOT match actual execution failures
# like "test_check_context_economy.py: FAILED (KeyboardInterrupt)".
INTERRUPTION_DOCUMENTATION_PATTERNS = [
    # PascalCase test class names (e.g. TestKeyboardInterruptBlocksCleanStatus)
    re.compile(r"\bTest[A-Z][a-zA-Z]*KeyboardInterrupt\b", re.IGNORECASE),
    re.compile(r"\bTestKeyboardInterrupt[A-Z][a-zA-Z]*\b", re.IGNORECASE),
    # Test case labels (TC-06 etc.)
    re.compile(r"TC-\d+.*KeyboardInterrupt", re.IGNORECASE),
    re.compile(r"KeyboardInterrupt.*TC-\d+", re.IGNORECASE),
    # Fixture directory names
    re.compile(r"fixture.*KeyboardInterrupt", re.IGNORECASE),
    re.compile(r"KeyboardInterrupt.*fixture", re.IGNORECASE),
    re.compile(r"bad-keyboardinterrupt", re.IGNORECASE),
    # Expected finding documentation
    re.compile(r"Expected finding.*INTERRUPT", re.IGNORECASE),
    re.compile(r"checker.*detect.*KeyboardInterrupt", re.IGNORECASE),
    re.compile(r"should.*detect.*KeyboardInterrupt", re.IGNORECASE),
    re.compile(r"KeyboardInterrupt.*should", re.IGNORECASE),
    re.compile(r"KeyboardInterrupt.*appears.*in", re.IGNORECASE),
    # Code/doc references to the concept (not executions)
    re.compile(r"INTERRUPTED_GATE_USER_INTERRUPTION", re.IGNORECASE),
    # test_xxx ... ok patterns (unittest output for a test NAME)
    re.compile(r"test_keyboard_interrupt\b.*\.\.\.\s*(?:ok|FAIL|ERROR|skip)", re.IGNORECASE),
]

# ---------------------------------------------------------------------------
# Affirmative hardware/runtime claim patterns — ACTUAL positive claims
# ---------------------------------------------------------------------------

# Broad legacy patterns (kept for INFO use only — do NOT drive BLOCKER alone)
HARDWARE_CLAIM_PATTERNS_BROAD = [
    re.compile(r"hardware.{0,20}validat", re.IGNORECASE),
    re.compile(r"physical.{0,10}e2e", re.IGNORECASE),
    re.compile(r"esp32.{0,20}real.{0,20}validat", re.IGNORECASE),
    re.compile(r"physical.{0,20}validat", re.IGNORECASE),
]

# Affirmative-only claim patterns — these drive BLOCKER detection
HARDWARE_AFFIRMATIVE_CLAIM_PATTERNS = [
    re.compile(r"hardware\s+validation\s+(passed|executed|completed|done|ran|succeeded|ok)", re.IGNORECASE),
    re.compile(r"hardware\s+validated\b", re.IGNORECASE),
    re.compile(r"physical.{0,10}e2e\s+(passed|executed|completed|ran|succeeded|ok)", re.IGNORECASE),
    re.compile(r"ESP32\s+(real|hardware).{0,10}(validated|validation\s+passed)", re.IGNORECASE),
    re.compile(r"physical\s+validation\s+(passed|executed|completed|done|ran|succeeded|ok)", re.IGNORECASE),
    re.compile(r"ESP32\s+real\s+validated", re.IGNORECASE),
    re.compile(r"hardware\s+test.{0,10}(passed|executed|ok)", re.IGNORECASE),
]

# Non-claim phrases for hardware — these SUPPRESS blocker detection
HARDWARE_NON_CLAIM_PATTERNS = [
    re.compile(r"hardware.{0,40}not.{0,20}claim", re.IGNORECASE),
    re.compile(r"hardware.{0,40}not.{0,20}execut", re.IGNORECASE),
    re.compile(r"hardware.{0,40}not.{0,20}run", re.IGNORECASE),
    re.compile(r"hardware.{0,40}not.{0,20}validat", re.IGNORECASE),
    re.compile(r"hardware-validation-not-claimed", re.IGNORECASE),
    re.compile(r"physical-e2e-not-run", re.IGNORECASE),
    re.compile(r"physical.{0,30}not.{0,20}execut", re.IGNORECASE),
    re.compile(r"not.{0,30}hardware.{0,20}validat", re.IGNORECASE),
    re.compile(r"without.{0,20}claiming", re.IGNORECASE),
    re.compile(r"does\s+not\s+claim", re.IGNORECASE),
    re.compile(r"not\s+claimed", re.IGNORECASE),
    re.compile(r"não.{0,20}validat", re.IGNORECASE),
    re.compile(r"não.{0,20}execut", re.IGNORECASE),
    re.compile(r"sem\s+validação\s+física", re.IGNORECASE),
    re.compile(r"native\s+tests\s+are\s+not\s+hardware", re.IGNORECASE),
    re.compile(r"production.?readiness.?not.?claimed", re.IGNORECASE),
    re.compile(r"HARDWARE_CLAIM_PATTERNS", re.IGNORECASE),
    re.compile(r"HARDWARE_CLAIM_WITHOUT_PHYSICAL_E2E", re.IGNORECASE),
]

# Affirmative-only runtime claim patterns — these drive BLOCKER detection
RUNTIME_AFFIRMATIVE_CLAIM_PATTERNS = [
    re.compile(r"runtime\s+validation\s+(passed|executed|completed|done|ran|succeeded|ok)", re.IGNORECASE),
    re.compile(r"runtime\s+validated\b", re.IGNORECASE),
    re.compile(r"runtime\s+validation\s+executed\s+successfully", re.IGNORECASE),
    re.compile(r"runtime\s+test.{0,10}(passed|executed|ok)", re.IGNORECASE),
]

# Non-claim phrases for runtime — these SUPPRESS blocker detection
RUNTIME_NON_CLAIM_PATTERNS = [
    re.compile(r"runtime.{0,40}not.{0,20}execut", re.IGNORECASE),
    re.compile(r"runtime.{0,40}not.{0,20}run", re.IGNORECASE),
    re.compile(r"runtime.{0,40}not.{0,20}claim", re.IGNORECASE),
    re.compile(r"runtime-validation-not-run", re.IGNORECASE),
    re.compile(r"runtime-validation-not-executed", re.IGNORECASE),
    re.compile(r"backend-runtime-validation-not-run", re.IGNORECASE),
    re.compile(r"not.{0,30}runtime.{0,20}validat", re.IGNORECASE),
    re.compile(r"RUNTIME_CLAIM_PATTERNS", re.IGNORECASE),
    re.compile(r"RUNTIME_CLAIM_WITHOUT_EXECUTION", re.IGNORECASE),
]

# ---------------------------------------------------------------------------
# Source file authority classification
# ---------------------------------------------------------------------------

# Files whose content is primarily analysis/advisory about OTHER runs.
# These can be scanned for informational purposes but should NOT trigger
# claim-based blockers on their own.
LOW_AUTHORITY_SOURCES = frozenset([
    "advisory-report.md",
    "detected-patterns.md",
    "recommendation.md",
    "risk-analysis.md",
    "before-after.md",
    "false-positive-analysis.md",
])

# Files that carry actual execution results with high authority.
HIGH_AUTHORITY_SOURCES = frozenset([
    "manifest.json",
    "commands.md",
    "validation-results.md",
    "test-results.md",
])

# Broad legacy patterns kept for backward compatibility (not used for blockers)
RUNTIME_CLAIM_PATTERNS = [
    re.compile(r"runtime.{0,20}validat", re.IGNORECASE),
    re.compile(r"runtime.{0,20}execut", re.IGNORECASE),
]

HARDWARE_CLAIM_PATTERNS = HARDWARE_CLAIM_PATTERNS_BROAD

# Backend gate patterns
MAVEN_COMMAND_PATTERNS = [
    re.compile(r"mvn\s+clean\s+test", re.IGNORECASE),
    re.compile(r"mvn\s+test", re.IGNORECASE),
    re.compile(r"./mvnw\s+test", re.IGNORECASE),
]

# Firmware gate patterns
FIRMWARE_TEST_PATTERNS = [
    re.compile(r"pio\s+test\s+-e\s+native", re.IGNORECASE),
    re.compile(r"check-native-tests\.ps1", re.IGNORECASE),
    re.compile(r"pio\s+run\b", re.IGNORECASE),
    re.compile(r"check-firmware-build\.ps1", re.IGNORECASE),
]

# Documentation gate patterns
DOCS_GATE_PATTERNS = [
    re.compile(r"documentation-core", re.IGNORECASE),
    re.compile(r"run-firmware-approval-review", re.IGNORECASE),
]

# Paths that imply backend code changed
BACKEND_PATH_PATTERNS = [
    re.compile(r"src/main/java/"),
    re.compile(r"src/test/java/"),
    re.compile(r"src/main/resources/db/"),
    re.compile(r"pom\.xml$"),
]

# Paths that imply firmware code changed
FIRMWARE_PATH_PATTERNS = [
    re.compile(r"src/.*\.(cpp|h|c)$"),
    re.compile(r"include/.*\.(h|hpp)$"),
    re.compile(r"test/test_native/.*\.(cpp|h)$"),
    re.compile(r"platformio\.ini$"),
    re.compile(r"lib/.*\.(cpp|h)$"),
]

# Paths that imply docs/governance changed
DOCS_PATH_PATTERNS = [
    re.compile(r"^docs/"),
    re.compile(r"^specs/"),
    re.compile(r"^skills/"),
    re.compile(r"governance-kit\.yaml$"),
]

# Minimum manifest fields required for NEW runs
REQUIRED_MANIFEST_FIELDS = [
    "runId",
    "status",
    "scope",
    "productCodeChanged",
    "backendCodeChanged",
    "firmwareCodeChanged",
    "runtimeValidationExecuted",
    "physicalE2eExecuted",
    "hardwareValidationExecuted",
    "qualityGatesSkipped",
]


# ---------------------------------------------------------------------------
# Data classes
# ---------------------------------------------------------------------------


class Severity(str, Enum):
    BLOCKER = "BLOCKER"
    WARNING = "WARNING"
    INFO = "INFO"


@dataclass
class Finding:
    severity: Severity
    code: str
    message: str
    source_file: str
    recommendation: str = ""

    def to_dict(self) -> dict:
        return {
            "severity": self.severity.value,
            "code": self.code,
            "message": self.message,
            "sourceFile": self.source_file,
            "recommendation": self.recommendation,
        }


@dataclass
class RunResult:
    run_path: str
    declared_status: str
    scope: str
    findings: List[Finding] = field(default_factory=list)

    @property
    def blocker_count(self) -> int:
        return sum(1 for f in self.findings if f.severity == Severity.BLOCKER)

    @property
    def warning_count(self) -> int:
        return sum(1 for f in self.findings if f.severity == Severity.WARNING)

    @property
    def info_count(self) -> int:
        return sum(1 for f in self.findings if f.severity == Severity.INFO)

    def to_dict(self) -> dict:
        return {
            "runPath": self.run_path,
            "declaredStatus": self.declared_status,
            "scope": self.scope,
            "findings": [f.to_dict() for f in self.findings],
        }


# ---------------------------------------------------------------------------
# Helper functions
# ---------------------------------------------------------------------------


def _read_file_safe(path: Path) -> Optional[str]:
    """Read file content, return None if missing."""
    if not path.exists():
        return None
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None


def _is_clean_status(status: str) -> bool:
    """Return True if the status contains clean terms WITHOUT pending qualifiers."""
    upper = status.upper()
    # Check if any pending/qualified term is present
    for term in PENDING_STATUS_TERMS:
        if term.upper() in upper:
            return False
    # Check if any clean term is present
    for term in CLEAN_STATUS_TERMS:
        if term.upper() in upper:
            return True
    return False


def _status_is_implemented_without_qualifier(status: str) -> bool:
    """
    Return True if status contains IMPLEMENTED but NOT a pending/warning qualifier.
    E.g.: IMPLEMENTED → True; IMPLEMENTED_PENDING_VALIDATION → False
    """
    upper = status.upper()
    if "IMPLEMENTED" not in upper:
        return False
    for term in PENDING_STATUS_TERMS:
        if term.upper() in upper:
            return False
    return True


def _detect_interruption(text: str) -> Optional[str]:
    """Return the interruption type found, or None.

    NOTE (P0.1): Uses affirmative-only patterns. Rule 5 now uses
    per-file contextual scanning for accurate blocker detection. This
    helper is retained for backward compatibility.
    """
    for pat in INTERRUPTION_AFFIRMATIVE_PATTERNS:
        m = pat.search(text)
        if m:
            word = m.group(0).upper()
            if "KEYBOARD" in word:
                return "USER_INTERRUPTION"
            if "TIMEOUT" in word:
                return "ENVIRONMENT_FAILURE"
            return "TOOLING_FAILURE"
    return None


def _has_exit_code(text: str) -> bool:
    """Return True if text contains a documented exit code."""
    for pat in EXIT_CODE_PATTERNS:
        if pat.search(text):
            return True
    return False


class CommandsParser:
    """
    Parses commands.md and classifies commands as EXECUTED, RECOMMENDED, or NOT_EXECUTED.

    Strategy:
    - Split content into sections by markdown headings.
    - For each section, decide classification based on heading keywords.
    - Within an EXECUTED section, a code block is an actual command.
    - Any code block in a RECOMMENDED section is classified as recommended.
    - Checks for exit code presence within the same section (or adjacent result line).
    """

    class CommandBlock:
        def __init__(self, text: str, classification: str, has_exit_code: bool):
            self.text = text
            self.classification = classification  # EXECUTED | RECOMMENDED | NOT_EXECUTED
            self.has_exit_code = has_exit_code

    def __init__(self, content: str):
        self.content = content
        self.command_blocks: List[CommandsParser.CommandBlock] = []
        self._parse()

    def _section_classification(self, heading: str) -> str:
        for pat in RECOMMENDED_SECTION_PATTERNS:
            if pat.search(heading):
                return "RECOMMENDED"
        return "EXECUTED"

    def _parse(self):
        # Split into sections by heading lines (# ## ###)
        section_re = re.compile(r"^(#{1,4})\s+(.+)$", re.MULTILINE)
        headings = list(section_re.finditer(self.content))

        sections: list[tuple[str, str]] = []
        for i, h in enumerate(headings):
            start = h.end()
            end = headings[i + 1].start() if i + 1 < len(headings) else len(self.content)
            heading_text = h.group(2)
            section_body = self.content[start:end]
            sections.append((heading_text, section_body))

        if not sections:
            sections = [("", self.content)]

        for heading, body in sections:
            classification = self._section_classification(heading)
            # Extract code blocks
            code_blocks = re.findall(r"```(?:\w+)?\n(.*?)```", body, re.DOTALL)
            if not code_blocks:
                # Also look for inline code-like commands (lines starting with `$` or with backticks)
                pass

            # Check if the section body (around or after the block) has an exit code
            has_ec = _has_exit_code(body)

            # Also check for "Result: (To be executed...)" pattern which means NOT_EXECUTED
            not_exec_result = re.search(
                r"Result[:\s]*\(To be executed", body, re.IGNORECASE
            )
            if not_exec_result and classification == "EXECUTED":
                classification = "NOT_EXECUTED"

            for block in code_blocks:
                block = block.strip()
                if block:
                    self.command_blocks.append(
                        CommandsParser.CommandBlock(block, classification, has_ec)
                    )

    @property
    def has_any_executed_command(self) -> bool:
        return any(b.classification == "EXECUTED" for b in self.command_blocks)

    @property
    def has_only_recommended_commands(self) -> bool:
        if not self.command_blocks:
            return False
        return all(
            b.classification in ("RECOMMENDED", "NOT_EXECUTED")
            for b in self.command_blocks
        )

    def has_executed_gate(self, patterns: List[re.Pattern]) -> bool:
        """Return True if any EXECUTED block matches any of the patterns."""
        for block in self.command_blocks:
            if block.classification == "EXECUTED":
                for pat in patterns:
                    if pat.search(block.text):
                        return True
        return False

    def has_executed_gate_with_exit_code(self, patterns: List[re.Pattern]) -> bool:
        """Return True if any EXECUTED block matching patterns also has a documented exit code."""
        for block in self.command_blocks:
            if block.classification == "EXECUTED" and block.has_exit_code:
                for pat in patterns:
                    if pat.search(block.text):
                        return True
        return False


# ---------------------------------------------------------------------------
# Evidence Run Checker
# ---------------------------------------------------------------------------


class EvidenceRunChecker:
    """Validates a single evidence run directory."""

    # Files that indicate an incomplete/stub run (untracked partial runs)
    MINIMUM_FILES_FOR_FULL_CHECK = {"manifest.json", "commands.md"}

    def __init__(self, run_dir: Path, is_new_run: bool = False):
        self.run_dir = run_dir
        self.is_new_run = is_new_run
        self.findings: List[Finding] = []

        # Loaded data
        self.manifest: Optional[dict] = None
        self.commands_content: Optional[str] = None
        self.validation_content: Optional[str] = None
        self.test_content: Optional[str] = None
        self.git_status_content: Optional[str] = None
        self.commands_parser: Optional[CommandsParser] = None

        # Per-file content keyed by filename for source-aware scanning
        # High-authority: manifest.json, commands.md, validation-results.md, test-results.md
        # Low-authority: advisory-report.md, detected-patterns.md, recommendation.md, etc.
        self._file_contents: dict[str, str] = {}  # filename -> text

    def _add(self, severity: Severity, code: str, message: str, source: str, rec: str = ""):
        self.findings.append(Finding(severity, code, message, source, rec))

    def _load_files(self) -> bool:
        """Load all evidence files. Return False if run is a stub (missing minimum files)."""
        present = {f.name for f in self.run_dir.iterdir() if f.is_file()}

        if not self.MINIMUM_FILES_FOR_FULL_CHECK.issubset(present):
            missing = self.MINIMUM_FILES_FOR_FULL_CHECK - present
            if "manifest.json" in missing:
                # Completely stub / untracked partial run
                self._add(
                    Severity.INFO,
                    "UNTRACKED_STUB_RUN",
                    f"Run directory is missing minimum files: {sorted(missing)}. Treating as stub.",
                    "directory",
                    "This run may be an untracked stub. No further checks performed.",
                )
                return False
            # Has manifest but no commands — still check
        return True

    def check(self) -> RunResult:
        full_path = str(self.run_dir)

        # Load files
        manifest_path = self.run_dir / "manifest.json"
        commands_path = self.run_dir / "commands.md"
        validation_path = self.run_dir / "validation-results.md"
        test_results_path = self.run_dir / "test-results.md"
        git_status_path = self.run_dir / "git-status-final.txt"

        # ── RULE: missing manifest.json ──────────────────────────────────
        manifest_text = _read_file_safe(manifest_path)
        if manifest_text is None:
            self._add(
                Severity.BLOCKER,
                "MISSING_MANIFEST",
                "manifest.json not found in evidence run directory.",
                "manifest.json",
                "Create manifest.json with the required schema fields.",
            )
            return RunResult(full_path, "UNKNOWN", "UNKNOWN", self.findings)

        try:
            self.manifest = json.loads(manifest_text)
        except json.JSONDecodeError as e:
            self._add(
                Severity.BLOCKER,
                "INVALID_MANIFEST_JSON",
                f"manifest.json is not valid JSON: {e}",
                "manifest.json",
                "Fix JSON syntax in manifest.json.",
            )
            return RunResult(full_path, "UNKNOWN", "UNKNOWN", self.findings)

        declared_status = self.manifest.get("status", "UNKNOWN")
        scope = self.manifest.get("scope", "UNKNOWN")
        run_id = self.manifest.get("runId", self.run_dir.name)

        result = RunResult(full_path, declared_status, scope)

        # ── Schema validation ────────────────────────────────────────────
        self._check_manifest_schema(result)

        # ── Load other files ─────────────────────────────────────────────
        commands_text = _read_file_safe(commands_path)
        self.validation_content = _read_file_safe(validation_path)
        self.test_content = _read_file_safe(test_results_path)
        self.git_status_content = _read_file_safe(git_status_path)

        # ── Build per-file content registry ──────────────────────────────
        # High-authority files (direct execution evidence)
        if manifest_text:
            self._file_contents["manifest.json"] = manifest_text
        if commands_text:
            self._file_contents["commands.md"] = commands_text
        if self.validation_content:
            self._file_contents["validation-results.md"] = self.validation_content
        if self.test_content:
            self._file_contents["test-results.md"] = self.test_content
        if self.git_status_content:
            self._file_contents["git-status-final.txt"] = self.git_status_content

        # Low-authority files (analysis/advisory about other runs)
        for low_auth_name in LOW_AUTHORITY_SOURCES:
            low_path = self.run_dir / low_auth_name
            low_text = _read_file_safe(low_path)
            if low_text:
                self._file_contents[low_auth_name] = low_text

        # Also pick up any other .md files present (summary.md etc.) as low-authority
        for fpath in self.run_dir.iterdir():
            if fpath.is_file() and fpath.name not in self._file_contents:
                extra_text = _read_file_safe(fpath)
                if extra_text:
                    self._file_contents[fpath.name] = extra_text

        # ── RULE: missing commands.md for clean status ───────────────────
        if commands_text is None:
            if _is_clean_status(declared_status) or _status_is_implemented_without_qualifier(declared_status):
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "MISSING_COMMANDS_MD",
                    f"commands.md not found. Status is '{declared_status}' which requires evidence of executed commands.",
                    "commands.md",
                    "Create commands.md documenting all executed commands with exit codes.",
                ))
            else:
                result.findings.append(Finding(
                    Severity.WARNING,
                    "MISSING_COMMANDS_MD",
                    "commands.md not found. Status is pending/blocked, but commands.md is expected.",
                    "commands.md",
                    "Add commands.md to document what was attempted.",
                ))
        else:
            self.commands_content = commands_text
            self.commands_parser = CommandsParser(commands_text)

        # ── Collect all textual evidence for cross-checks (Rules 3, 6 only) ─
        all_evidence_text = " ".join(filter(None, [
            manifest_text,
            commands_text,
            self.validation_content,
            self.test_content,
            self.git_status_content,
        ]))

        # ── Apply all rules ──────────────────────────────────────────────
        self._rule1_clean_status_needs_execution(result, declared_status)
        self._rule2_implemented_without_qualifier(result, declared_status)
        self._rule3_not_executed_contradicts_claim(result, declared_status)
        self._rule4_recommended_not_counted(result, declared_status)
        self._rule5_interruption_blocks_clean_status(result, declared_status)
        self._rule6_manifest_evidence_conflict(result, declared_status)
        self._rule7_claim_separation(result, declared_status)

        # ── Gate obligation checks ───────────────────────────────────────
        self._check_backend_gate(result, declared_status)
        self._check_firmware_gate(result, declared_status)
        self._check_docs_gate(result, declared_status)

        # Merge all findings into result
        result.findings.extend(self.findings)
        return result

    # ── Schema check ────────────────────────────────────────────────────────

    def _check_manifest_schema(self, result: RunResult):
        if self.manifest is None:
            return
        missing = [f for f in REQUIRED_MANIFEST_FIELDS if f not in self.manifest]
        if missing:
            severity = Severity.BLOCKER if self.is_new_run else Severity.WARNING
            for field_name in missing:
                result.findings.append(Finding(
                    severity,
                    "MANIFEST_MISSING_FIELD",
                    f"manifest.json is missing required field: '{field_name}'.",
                    "manifest.json",
                    f"Add '{field_name}' to manifest.json." if self.is_new_run
                    else f"Consider adding '{field_name}' to manifest.json (advisory for legacy runs).",
                ))

    # ── Rule 1 ───────────────────────────────────────────────────────────────

    def _rule1_clean_status_needs_execution(self, result: RunResult, status: str):
        """BLOCKER: Clean status requires at least one EXECUTED command with exit code."""
        if not (_is_clean_status(status) or _status_is_implemented_without_qualifier(status)):
            return
        if self.commands_parser is None:
            return  # Already reported missing commands.md

        if self.commands_parser.has_only_recommended_commands:
            result.findings.append(Finding(
                Severity.BLOCKER,
                "CLEAN_STATUS_NO_EXECUTED_COMMANDS",
                f"Status '{status}' is clean but commands.md contains only recommended/not-executed commands.",
                "commands.md",
                "Execute required gates and document results with exit codes, OR downgrade status to PENDING_VALIDATION.",
            ))
        elif not self.commands_parser.has_any_executed_command:
            result.findings.append(Finding(
                Severity.BLOCKER,
                "CLEAN_STATUS_NO_EXECUTED_COMMANDS",
                f"Status '{status}' is clean but no executed commands were found in commands.md.",
                "commands.md",
                "Execute required gates and document results with exit codes.",
            ))

    # ── Rule 2 ───────────────────────────────────────────────────────────────

    def _rule2_implemented_without_qualifier(self, result: RunResult, status: str):
        """
        BLOCKER: Plain IMPLEMENTED without PENDING/WITH_WARNINGS is not acceptable
        if mandatory gates were not executed (handled by gate checks). This rule
        only adds an INFO to confirm when IMPLEMENTED_PENDING_VALIDATION is correct.
        """
        upper = status.upper()
        if "IMPLEMENTED" in upper and any(t.upper() in upper for t in PENDING_STATUS_TERMS):
            result.findings.append(Finding(
                Severity.INFO,
                "PENDING_VALIDATION_STATUS_CORRECT",
                f"Status '{status}' correctly uses a pending/qualified qualifier. No full gate execution required.",
                "manifest.json",
                "",
            ))

    # ── Rule 3 ───────────────────────────────────────────────────────────────

    def _rule3_not_executed_contradicts_claim(self, result: RunResult, status: str):
        """BLOCKER: NOT_EXECUTED in manifest fields contradicts clean status claims."""
        if self.manifest is None:
            return

        not_exec_fields = {
            "mavenBuild": "backend build gate",
            "testExecutionStatus": "test execution",
            "governanceProfiles": "governance profile gate",
            "databaseMigration": "database migration validation",
        }

        is_clean = _is_clean_status(status) or _status_is_implemented_without_qualifier(status)
        if not is_clean:
            return

        for field_name, description in not_exec_fields.items():
            value = self.manifest.get(field_name)
            if isinstance(value, str) and "NOT_EXECUTED" in value.upper():
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "NOT_EXECUTED_CONTRADICTS_CLEAN_STATUS",
                    f"manifest.json field '{field_name}' = '{value}' but status is '{status}' (clean claim).",
                    "manifest.json",
                    f"Execute the {description} gate and update the manifest, OR downgrade status to PENDING_VALIDATION.",
                ))

        # Also check if qualityGatesSkipped is true with clean status
        if self.manifest.get("qualityGatesSkipped") is True:
            result.findings.append(Finding(
                Severity.BLOCKER,
                "QUALITY_GATES_SKIPPED_WITH_CLEAN_STATUS",
                f"manifest.json declares qualityGatesSkipped=true but status is '{status}' (clean claim).",
                "manifest.json",
                "Execute skipped quality gates or downgrade status.",
            ))

    # ── Rule 4 ───────────────────────────────────────────────────────────────

    def _rule4_recommended_not_counted(self, result: RunResult, status: str):
        """
        INFO: Confirm that recommended sections are present but not treated as executed.
        Already enforced by CommandsParser classification. This rule adds an INFO note.
        """
        if self.commands_parser is None:
            return

        recommended_count = sum(
            1 for b in self.commands_parser.command_blocks
            if b.classification in ("RECOMMENDED", "NOT_EXECUTED")
        )
        executed_count = sum(
            1 for b in self.commands_parser.command_blocks
            if b.classification == "EXECUTED"
        )

        if recommended_count > 0 and executed_count > 0:
            result.findings.append(Finding(
                Severity.INFO,
                "RECOMMENDED_COMMANDS_CORRECTLY_SEPARATED",
                f"commands.md contains {recommended_count} recommended/not-executed block(s) and {executed_count} executed block(s). Recommended commands are NOT counted as executed.",
                "commands.md",
                "",
            ))
        elif recommended_count > 0 and executed_count == 0:
            # This is the dangerous case — handled by Rule 1
            pass

    # ── Rule 5 ───────────────────────────────────────────────────────────────

    def _rule5_interruption_blocks_clean_status(
        self, result: RunResult, status: str
    ):
        """
        BLOCKER: Real execution interruption blocks clean status.

        Hardened logic (P0.1):
        - Scans files individually with source-awareness.
        - Low-authority sources (advisory-report.md, detected-patterns.md, etc.)
          are skipped for interruption detection.
        - Only fires if an AFFIRMATIVE interruption pattern is found (e.g.
          FAILED (KeyboardInterrupt), Result: INTERRUPTED, exit_code=1).
        - Suppresses if the matching text is in a documentation/test/fixture context.
        """
        if not (_is_clean_status(status) or _status_is_implemented_without_qualifier(status)):
            return

        found_interruption: Optional[str] = None
        found_source: Optional[str] = None

        for filename, text in self._file_contents.items():
            # Skip low-authority sources entirely
            if filename in LOW_AUTHORITY_SOURCES:
                continue

            # Check each line for affirmative interruption patterns
            lines = text.splitlines()
            for line in lines:
                line_stripped = line.strip()
                if not line_stripped:
                    continue

                # Skip lines that are clearly in documentation/test/fixture context
                is_doc_context = any(
                    pat.search(line_stripped)
                    for pat in INTERRUPTION_DOCUMENTATION_PATTERNS
                )
                if is_doc_context:
                    continue

                # Check for affirmative interruption pattern on this line
                for pat in INTERRUPTION_AFFIRMATIVE_PATTERNS:
                    if pat.search(line_stripped):
                        # Determine type
                        lower = line_stripped.lower()
                        if "keyboard" in lower:
                            found_interruption = "USER_INTERRUPTION"
                        elif "timeout" in lower:
                            found_interruption = "ENVIRONMENT_FAILURE"
                        else:
                            found_interruption = "TOOLING_FAILURE"
                        found_source = filename
                        break

                if found_interruption:
                    break
            if found_interruption:
                break

        if found_interruption:
            result.findings.append(Finding(
                Severity.BLOCKER,
                f"INTERRUPTED_GATE_{found_interruption}",
                f"Evidence in '{found_source}' contains a real execution interruption indicator but status is '{status}' (clean claim). Classified as: {found_interruption}.",
                found_source or "validation-results.md or commands.md",
                "Re-run the interrupted gate to completion, OR downgrade status to PENDING_VALIDATION/IMPLEMENTED_WITH_WARNINGS.",
            ))

    # ── Rule 6 ───────────────────────────────────────────────────────────────

    def _rule6_manifest_evidence_conflict(self, result: RunResult, status: str):
        """BLOCKER: Manifest contradicts evidence files."""
        if self.manifest is None:
            return

        # Check: manifest says testExecutionStatus NOT_EXECUTED but test-results says PASSED
        test_status_in_manifest = str(self.manifest.get("testExecutionStatus", "")).upper()
        if "NOT_EXECUTED" in test_status_in_manifest and self.test_content:
            upper_test = self.test_content.upper()
            if re.search(r"\bPASSED\b", upper_test) or re.search(r"\bSUCCESS\b", upper_test):
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "MANIFEST_EVIDENCE_CONFLICT",
                    "manifest.json declares testExecutionStatus=NOT_EXECUTED but test-results.md contains PASSED/SUCCESS indicators.",
                    "manifest.json vs test-results.md",
                    "Reconcile: either update manifest to reflect actual test results, or correct test-results.md.",
                ))

        # Check: commands.md says no commands executed but validation-results says PASSED
        if (
            self.commands_parser is not None
            and not self.commands_parser.has_any_executed_command
            and self.validation_content
        ):
            if re.search(r"\bPASSED\b", self.validation_content, re.IGNORECASE):
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "COMMAND_VALIDATION_CONFLICT",
                    "commands.md has no executed commands but validation-results.md claims PASSED.",
                    "commands.md vs validation-results.md",
                    "Document the actual executed commands in commands.md or correct validation-results.md.",
                ))

        # Check: manifest.testResults shows tests but testExecutionStatus is NOT_EXECUTED
        test_results = self.manifest.get("testResults", {})
        if isinstance(test_results, dict):
            total = test_results.get("totalTests", 0)
            if total > 0 and "NOT_EXECUTED" in test_status_in_manifest:
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "MANIFEST_EVIDENCE_CONFLICT",
                    f"manifest.json.testResults shows {total} tests but testExecutionStatus=NOT_EXECUTED.",
                    "manifest.json",
                    "Fix testExecutionStatus to match actual test execution.",
                ))

    # ── Rule 7 ───────────────────────────────────────────────────────────────

    def _rule7_claim_separation(self, result: RunResult, status: str):
        """
        Enforce clear separation of claim types.
        """
        if self.manifest is None:
            return

        hardware_validation = self.manifest.get("hardwareValidationExecuted", False)
        physical_e2e = self.manifest.get("physicalE2eExecuted", False)

        has_hardware_claim = self._scan_affirmative_claim(
            HARDWARE_AFFIRMATIVE_CLAIM_PATTERNS,
            HARDWARE_NON_CLAIM_PATTERNS,
        )

        if has_hardware_claim and not physical_e2e:
            all_text = " ".join(self._file_contents.values())
            if re.search(r"MANUAL_PHYSICAL_DEMO", all_text, re.IGNORECASE):
                result.findings.append(Finding(
                    Severity.WARNING,
                    "MANUAL_DEMO_NOT_AUTOMATED_E2E",
                    "Evidence references a physical/hardware event but physicalE2eExecuted=false. Manual demo noted.",
                    "manifest.json",
                    "Classify as MANUAL_PHYSICAL_DEMO, not as automated physical-e2e.",
                ))
            else:
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "HARDWARE_CLAIM_WITHOUT_PHYSICAL_E2E",
                    "Evidence claims hardware/physical validation but physicalE2eExecuted=false in manifest.",
                    "manifest.json",
                    "Set physicalE2eExecuted=true with physical evidence, OR remove the hardware validation claim.",
                ))

        runtime_executed = self.manifest.get("runtimeValidationExecuted", False)
        has_runtime_claim = self._scan_affirmative_claim(
            RUNTIME_AFFIRMATIVE_CLAIM_PATTERNS,
            RUNTIME_NON_CLAIM_PATTERNS,
        )

        if has_runtime_claim and not runtime_executed:
            all_text = " ".join(self._file_contents.values())
            if not re.search(r"approval.{0,10}review", all_text, re.IGNORECASE):
                result.findings.append(Finding(
                    Severity.BLOCKER,
                    "RUNTIME_CLAIM_WITHOUT_EXECUTION",
                    "Evidence claims runtime validation but runtimeValidationExecuted=false in manifest.",
                    "manifest.json",
                    "Execute runtime validation and document the command + exit code + result, OR remove the runtime claim.",
                ))

        # native tests != hardware validation (INFO)
        if self.manifest.get("firmwareCodeChanged", False) and not physical_e2e:
            result.findings.append(Finding(
                Severity.INFO,
                "NATIVE_TESTS_NOT_HARDWARE_VALIDATION",
                "Firmware code changed. Native tests validate compile-time logic only \u2014 they do NOT constitute hardware validation.",
                "manifest.json",
                "",
            ))

    def _scan_affirmative_claim(
        self,
        affirmative_patterns: List[re.Pattern],
        non_claim_patterns: List[re.Pattern],
    ) -> bool:
        """
        Scan per-file content for an affirmative claim.

        Rules (P0.1 hardening):
        1. High-authority files are scanned (manifest.json, commands.md,
           validation-results.md, test-results.md).
        2. If a non-claim suppression pattern is found in the same file as
           a potential affirmative match, that file's match is suppressed.
        3. Low-authority files (advisory-report.md, detected-patterns.md,
           recommendation.md, risk-analysis.md, etc.) are NOT scanned —
           they describe findings of other runs or future recommendations,
           not claims of the current run.
        4. Returns True only if an unsuppressed affirmative claim is found.
        """
        for filename in HIGH_AUTHORITY_SOURCES:
            text = self._file_contents.get(filename)
            if not text:
                continue

            has_affirm = any(pat.search(text) for pat in affirmative_patterns)
            if not has_affirm:
                continue

            # Check if a non-claim pattern suppresses this file's match
            has_non_claim = any(pat.search(text) for pat in non_claim_patterns)
            if has_non_claim:
                continue

            # Affirmative claim found in high-authority source without suppression
            return True

        # Low-authority sources are NOT scanned for blocker-triggering claims
        return False

    # ── Gate obligation checks ───────────────────────────────────────────────


    def _check_backend_gate(self, result: RunResult, status: str):
        """If backend code changed, mvn clean test must be documented."""
        if self.manifest is None:
            return
        backend_changed = self.manifest.get("backendCodeChanged", False)

        # Also infer from filesModified/filesCreated paths
        if not backend_changed:
            all_files = (
                self.manifest.get("filesCreated", []) + self.manifest.get("filesModified", [])
            )
            backend_changed = any(
                any(pat.search(f) for pat in BACKEND_PATH_PATTERNS) for f in all_files
            )

        if not backend_changed:
            return

        # If status is pending, no blocker
        is_pending = any(t.upper() in status.upper() for t in PENDING_STATUS_TERMS)
        if is_pending:
            result.findings.append(Finding(
                Severity.INFO,
                "BACKEND_GATE_DEFERRED",
                "Backend code changed. Maven gate is deferred (status indicates PENDING_VALIDATION).",
                "manifest.json",
                "",
            ))
            return

        # Status is clean — must have maven evidence
        if self.commands_parser and not self.commands_parser.has_executed_gate(MAVEN_COMMAND_PATTERNS):
            result.findings.append(Finding(
                Severity.BLOCKER,
                "BACKEND_GATE_MISSING",
                f"backendCodeChanged=true but no executed 'mvn clean test' (or equivalent) found in commands.md. Status: '{status}'.",
                "commands.md",
                "Execute 'mvn clean test' and document the result with exit code, OR downgrade status to IMPLEMENTED_PENDING_VALIDATION.",
            ))

    def _check_firmware_gate(self, result: RunResult, status: str):
        """If firmware code changed, at least one native/build gate must be executed."""
        if self.manifest is None:
            return
        firmware_changed = self.manifest.get("firmwareCodeChanged", False)

        if not firmware_changed:
            all_files = (
                self.manifest.get("filesCreated", []) + self.manifest.get("filesModified", [])
            )
            firmware_changed = any(
                any(pat.search(f) for pat in FIRMWARE_PATH_PATTERNS) for f in all_files
            )

        if not firmware_changed:
            return

        is_pending = any(t.upper() in status.upper() for t in PENDING_STATUS_TERMS)
        if is_pending:
            result.findings.append(Finding(
                Severity.INFO,
                "FIRMWARE_GATE_DEFERRED",
                "Firmware code changed. Firmware test gate is deferred (status indicates PENDING_VALIDATION).",
                "manifest.json",
                "",
            ))
            return

        if self.commands_parser and not self.commands_parser.has_executed_gate(FIRMWARE_TEST_PATTERNS):
            result.findings.append(Finding(
                Severity.BLOCKER,
                "FIRMWARE_GATE_MISSING",
                f"firmwareCodeChanged=true but no executed firmware test/build gate found in commands.md. Status: '{status}'.",
                "commands.md",
                "Execute 'pio test -e native' or 'check-native-tests.ps1' and document result with exit code, OR downgrade status to IMPLEMENTED_PENDING_VALIDATION.",
            ))

    def _check_docs_gate(self, result: RunResult, status: str):
        """If docs/governance changed, documentation-core must be evidenced."""
        if self.manifest is None:
            return

        # Only check if docs changed AND status is clean
        all_files = (
            self.manifest.get("filesCreated", []) + self.manifest.get("filesModified", [])
        )
        docs_changed = any(
            any(pat.search(f) for pat in DOCS_PATH_PATTERNS) for f in all_files
        )

        if not docs_changed:
            return

        is_clean = _is_clean_status(status)
        is_pending = any(t.upper() in status.upper() for t in PENDING_STATUS_TERMS)

        if is_pending:
            result.findings.append(Finding(
                Severity.INFO,
                "DOCS_GATE_DEFERRED",
                "Docs/governance files changed. Documentation-core gate is deferred (status is pending).",
                "manifest.json",
                "",
            ))
            return

        if is_clean and self.commands_parser and not self.commands_parser.has_executed_gate(DOCS_GATE_PATTERNS):
            result.findings.append(Finding(
                Severity.WARNING,
                "DOCS_GATE_MISSING",
                "Docs/governance files changed but no documentation-core or approval-review gate found in commands.md.",
                "commands.md",
                "Run 'run-firmware-approval-review.ps1' or equivalent docs gate, OR set status to PENDING_DOCUMENTATION_VALIDATION.",
            ))


# ---------------------------------------------------------------------------
# --changed-only: detect changed evidence runs via git
# ---------------------------------------------------------------------------


def _get_changed_runs(repo_root: Path) -> list[tuple[Path, bool]]:
    """
    Returns list of (run_path, is_new_run) tuples for evidence runs that
    appear in git status (tracked, staged, or untracked within the runs directory).
    """
    runs_dir = repo_root / "docs" / "evidence" / "runs"
    changed_runs: dict[str, bool] = {}

    try:
        # Tracked + staged changes
        result = subprocess.run(
            ["git", "status", "--porcelain", "--", "docs/evidence/runs/"],
            capture_output=True,
            text=True,
            cwd=str(repo_root),
        )
        for line in result.stdout.splitlines():
            if len(line) < 4:
                continue
            path_part = line[3:].strip().split(" -> ")[-1]  # handle renames
            parts = Path(path_part).parts
            if len(parts) >= 4:
                run_name = parts[3]
                run_path = runs_dir / run_name
                if run_path.is_dir():
                    changed_runs[str(run_path)] = True

        # Untracked directories
        result_untracked = subprocess.run(
            ["git", "ls-files", "--others", "--directory", "--exclude-standard", "docs/evidence/runs/"],
            capture_output=True,
            text=True,
            cwd=str(repo_root),
        )
        for line in result_untracked.stdout.splitlines():
            line = line.rstrip("/")
            parts = Path(line).parts
            if len(parts) >= 4:
                run_name = parts[3]
                run_path = runs_dir / run_name
                if run_path.is_dir() and str(run_path) not in changed_runs:
                    changed_runs[str(run_path)] = True

    except (subprocess.SubprocessError, FileNotFoundError):
        pass

    return [(Path(p), True) for p in changed_runs]


# ---------------------------------------------------------------------------
# Main orchestrator
# ---------------------------------------------------------------------------


def check_runs(
    run_dirs: list[tuple[Path, bool]],
    advisory: bool,
    json_out: Optional[str],
    repo_root: Path,
) -> int:
    """Run checks on all provided run directories. Return exit code."""

    all_results: List[RunResult] = []

    for run_dir, is_new in run_dirs:
        checker = EvidenceRunChecker(run_dir, is_new_run=is_new)
        result = checker.check()
        all_results.append(result)

    total_blockers = sum(r.blocker_count for r in all_results)
    total_warnings = sum(r.warning_count for r in all_results)
    total_info = sum(r.info_count for r in all_results)
    runs_checked = len(all_results)

    def _print(*args, **kwargs):
        """Unicode-safe print for Windows cp1252 terminals."""
        text = " ".join(str(a) for a in args)
        try:
            print(text, **{k: v for k, v in kwargs.items() if k != "end"})
        except UnicodeEncodeError:
            safe = text.encode("ascii", errors="replace").decode("ascii")
            print(safe, **{k: v for k, v in kwargs.items() if k != "end"})

    for result in all_results:
        if result.blocker_count == 0 and result.warning_count == 0:
            if result.info_count == 0:
                continue
        _print(f"\n{'='*70}")
        _print(f"Run: {result.run_path}")
        _print(f"Status declared: {result.declared_status}")
        _print(f"Scope: {result.scope}")
        _print(f"Blockers: {result.blocker_count}  Warnings: {result.warning_count}  Info: {result.info_count}")
        for finding in sorted(result.findings, key=lambda f: ["BLOCKER","WARNING","INFO"].index(f.severity.value)):
            marker = {"BLOCKER": "[BLOCKER]", "WARNING": "[WARNING]", "INFO": "[INFO]   "}.get(finding.severity.value, "[?]")
            _print(f"\n  {marker} {finding.code}")
            _print(f"     {finding.message}")
            if finding.source_file:
                _print(f"     Source: {finding.source_file}")
            if finding.recommendation:
                _print(f"     Recommendation: {finding.recommendation}")

    print(f"\n{'='*70}")
    if total_blockers == 0:
        print("QUALITY_GATE_EVIDENCE_OK" if total_warnings == 0 and total_info == 0 else "QUALITY_GATE_EVIDENCE_OK_WITH_NOTES")
    elif advisory:
        print("QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS")
    else:
        print("QUALITY_GATE_EVIDENCE_BLOCKED")

    print(f"Runs checked: {runs_checked}")
    print(f"Blockers: {total_blockers}")
    print(f"Warnings: {total_warnings}")
    print(f"Info: {total_info}")

    if advisory and total_blockers > 0:
        print("Exit code: 0 because advisory mode is enabled")

    # ── JSON output ──────────────────────────────────────────────────────────
    if json_out:
        if total_blockers == 0 and total_warnings == 0:
            overall_status = "QUALITY_GATE_EVIDENCE_OK"
        elif advisory:
            overall_status = "QUALITY_GATE_EVIDENCE_ADVISORY_FINDINGS"
        else:
            overall_status = "QUALITY_GATE_EVIDENCE_BLOCKED"

        report = {
            "schemaVersion": SCHEMA_VERSION,
            "mode": "advisory" if advisory else "normal",
            "status": overall_status,
            "runsChecked": runs_checked,
            "blockerCount": total_blockers,
            "warningCount": total_warnings,
            "infoCount": total_info,
            "runs": [r.to_dict() for r in all_results],
        }
        out_path = Path(json_out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
        print(f"\nJSON report written to: {out_path}")

    # ── Exit code ────────────────────────────────────────────────────────────
    if advisory:
        return 0
    return 1 if total_blockers > 0 else 0


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Quality Gate Evidence Consistency Checker (advisory mode supported)"
    )

    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument(
        "--run",
        metavar="PATH",
        help="Validate a specific evidence run directory.",
    )
    group.add_argument(
        "--changed-only",
        action="store_true",
        help="Validate only evidence runs with changes tracked by git.",
    )

    parser.add_argument(
        "--advisory",
        action="store_true",
        help="Advisory mode: report findings but always exit 0 (unless critical error).",
    )
    parser.add_argument(
        "--json-out",
        metavar="PATH",
        help="Write JSON report to this path.",
    )

    args = parser.parse_args()

    # Find repo root
    repo_root = Path(__file__).resolve().parent.parent.parent

    run_dirs: list[tuple[Path, bool]] = []

    if args.run:
        target = Path(args.run)
        if not target.is_absolute():
            target = repo_root / target
        if not target.is_dir():
            print(f"ERROR: Run directory not found: {target}", file=sys.stderr)
            return 2
        run_dirs = [(target, False)]
    elif args.changed_only:
        run_dirs = _get_changed_runs(repo_root)
        if not run_dirs:
            print("No changed evidence runs detected via git.")
            print("QUALITY_GATE_EVIDENCE_OK")
            print("Runs checked: 0")
            print("Blockers: 0")
            print("Warnings: 0")
            if args.json_out:
                report = {
                    "schemaVersion": SCHEMA_VERSION,
                    "mode": "advisory" if args.advisory else "normal",
                    "status": "QUALITY_GATE_EVIDENCE_OK",
                    "runsChecked": 0,
                    "blockerCount": 0,
                    "warningCount": 0,
                    "infoCount": 0,
                    "runs": [],
                }
                out_path = Path(args.json_out)
                out_path.parent.mkdir(parents=True, exist_ok=True)
                out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
                print(f"JSON report written to: {out_path}")
            return 0

    return check_runs(run_dirs, args.advisory, args.json_out, repo_root)


if __name__ == "__main__":
    sys.exit(main())
