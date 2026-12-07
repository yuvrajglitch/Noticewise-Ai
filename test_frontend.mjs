import test from "node:test";
import assert from "node:assert/strict";

import {
  FICTIONAL_SAMPLE_NOTICE,
  MAX_PDF_BYTES,
  formatCopyableSummary,
  toggleChecklistState,
  validatePdfFile,
} from "./app.js";

test("validatePdfFile accepts valid PDFs and rejects invalid extensions, empty, or oversized files", () => {
  assert.equal(validatePdfFile(null), "Please select a PDF notice to upload.");
  assert.equal(validatePdfFile({ name: "script.exe", size: 120 }), "Only .pdf files are supported.");
  assert.equal(validatePdfFile({ name: "empty.pdf", size: 0 }), "Uploaded PDF file is empty.");
  assert.equal(
    validatePdfFile({ name: "huge.pdf", size: MAX_PDF_BYTES + 1 }),
    "PDF exceeds the 5 MB limit."
  );
  assert.equal(validatePdfFile({ name: "exam_notice.PDF", size: 2048 }), null);
});

test("toggleChecklistState toggles items immutably without mutating prior state", () => {
  const s0 = {};
  const s1 = toggleChecklistState(s0, "act-1");
  assert.equal(s0["act-1"], undefined);
  assert.equal(s1["act-1"], true);
  const s2 = toggleChecklistState(s1, "act-1");
  assert.equal(s2["act-1"], false);
});

test("formatCopyableSummary formats title, deadlines, and checklist completion", () => {
  const out = formatCopyableSummary(
    {
      title: "Semester III Exam Registration",
      category: "Examination",
      summary: "Register by 15 December 2026.",
      deadlines: [{ label: "Last Date", date_text: "15 December 2026" }],
      actions: [
        { id: "act-1", task: "Verify subject details" },
        { id: "act-2", task: "Pay ₹800 fee" },
      ],
    },
    { "act-1": true }
  );
  assert.match(out, /Semester III Exam Registration \(Examination\)/);
  assert.match(out, /- Last Date: 15 December 2026/);
  assert.match(out, /- \[x\] Verify subject details/);
  assert.match(out, /- \[ \] Pay ₹800 fee/);
});

test("FICTIONAL_SAMPLE_NOTICE contains expected demo date and fee", () => {
  assert.match(FICTIONAL_SAMPLE_NOTICE, /15 December 2026/);
  assert.match(FICTIONAL_SAMPLE_NOTICE, /₹800/);
});
