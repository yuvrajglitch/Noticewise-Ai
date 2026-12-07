export const MAX_PDF_BYTES = 5 * 1024 * 1024;

export const FICTIONAL_SAMPLE_NOTICE =
  "Fictional Examination Registration Notice\n\n" +
  "Students enrolled in Semester III must complete examination registration by 15 December 2026. " +
  "Students should verify their subject details before submitting the form. " +
  "A registration fee of ₹800 is mentioned in this sample notice. " +
  "Students who have pending academic requirements should contact the college examination office. " +
  "This is a fictional sample created for testing NoticeWise AI.";

/** Validate an uploaded PDF file before sending to the backend. */
export function validatePdfFile(file) {
  if (!file) return "Please select a PDF notice to upload.";
  if (!String(file.name || "").toLowerCase().endsWith(".pdf")) {
    return "Only .pdf files are supported.";
  }
  if (file.size === 0) return "Uploaded PDF file is empty.";
  if (file.size > MAX_PDF_BYTES) return "PDF exceeds the 5 MB limit.";
  return null;
}

/** Toggle checklist completion immutably and return updated map. */
export function toggleChecklistState(state, actionId) {
  return { ...state, [actionId]: !state[actionId] };
}

/** Build a clean plain-text summary + checklist for clipboard copy. */
export function formatCopyableSummary(analysis, completedMap = {}) {
  const lines = [
    `${analysis.title} (${analysis.category})`,
    "",
    analysis.summary,
    "",
    "Deadlines:",
    ...(analysis.deadlines.length
      ? analysis.deadlines.map((d) => `- ${d.label}: ${d.date_text}`)
      : ["- Not specified in the notice."]),
    "",
    "Checklist:",
    ...(analysis.actions.length
      ? analysis.actions.map((a) => `- [${completedMap[a.id] ? "x" : " "}] ${a.task}`)
      : ["- No actions specified."]),
  ];
  return lines.join("\n");
}

function announce(msg) {
  const el = document.getElementById("sr-status");
  if (!el) return;
  el.textContent = "";
  window.setTimeout(() => { el.textContent = msg; }, 20);
}

async function fetchJson(url, options) {
  const response = await fetch(url, { ...options, cache: "no-store" });
  let data = {};
  try {
    data = await response.json();
  } catch {
    // Non-JSON response fallback
  }
  if (!response.ok) {
    throw new Error(data.detail || `Request failed (${response.status}).`);
  }
  return data;
}

function initApp() {
  const form = document.getElementById("notice-form");
  const tabText = document.getElementById("tab-text");
  const tabPdf = document.getElementById("tab-pdf");
  const panelText = document.getElementById("panel-text");
  const panelPdf = document.getElementById("panel-pdf");
  const textarea = document.getElementById("notice-textarea");
  const fileInput = document.getElementById("pdf-file-input");
  const fileMeta = document.getElementById("pdf-file-meta");
  const langSelect = document.getElementById("language-select");
  const analyzeBtn = document.getElementById("analyze-btn");
  const retryBtn = document.getElementById("retry-btn");
  const inputError = document.getElementById("input-error");
  const emptyState = document.getElementById("empty-state");
  const resultsRegion = document.getElementById("results-region");

  let mode = "text";
  let currentAnalysis = null;
  let completedMap = {};
  let activeController = null;
  let lastAction = null;

  const tabs = [tabText, tabPdf];
  function selectTab(target) {
    mode = target === tabText ? "text" : "pdf";
    for (const t of tabs) {
      const on = t === target;
      t.setAttribute("aria-selected", String(on));
      t.tabIndex = on ? 0 : -1;
    }
    panelText.hidden = mode !== "text";
    panelPdf.hidden = mode !== "pdf";
    inputError.hidden = true;
    target.focus();
  }

  for (const t of tabs) {
    t.addEventListener("click", () => selectTab(t));
    t.addEventListener("keydown", (e) => {
      const idx = tabs.indexOf(t);
      if (e.key === "ArrowRight" || e.key === "ArrowLeft") {
        e.preventDefault();
        selectTab(tabs[(idx + 1) % tabs.length]);
      } else if (e.key === "Home") {
        e.preventDefault();
        selectTab(tabs[0]);
      } else if (e.key === "End") {
        e.preventDefault();
        selectTab(tabs[tabs.length - 1]);
      }
    });
  }

  document.getElementById("load-sample-btn").addEventListener("click", () => {
    textarea.value = FICTIONAL_SAMPLE_NOTICE;
    inputError.hidden = true;
    announce("Loaded fictional sample notice.");
  });

  fileInput.addEventListener("change", () => {
    inputError.hidden = true;
    const f = fileInput.files?.[0];
    const err = f ? validatePdfFile(f) : null;
    if (err) {
      inputError.textContent = err;
      inputError.hidden = false;
      fileMeta.hidden = true;
      fileInput.value = "";
      return;
    }
    if (f) {
      fileMeta.textContent = `Selected: ${f.name} (${(f.size / 1024).toFixed(1)} KB)`;
      fileMeta.hidden = false;
    }
  });

  function renderChecklist() {
    const listEl = document.getElementById("res-actions");
    const countEl = document.getElementById("checklist-count");
    const actions = currentAnalysis?.actions || [];
    const done = actions.filter((a) => completedMap[a.id]).length;
    countEl.textContent = `${done}/${actions.length}`;

    const frag = document.createDocumentFragment();
    if (actions.length === 0) {
      const li = document.createElement("li");
      li.textContent = "No specific student actions were found in this notice.";
      frag.appendChild(li);
    } else {
      for (const act of actions) {
        const li = document.createElement("li");
        const lbl = document.createElement("label");
        const cb = document.createElement("input");
        cb.type = "checkbox";
        cb.checked = Boolean(completedMap[act.id]);
        cb.addEventListener("change", () => {
          completedMap = toggleChecklistState(completedMap, act.id);
          renderChecklist();
        });
        const span = document.createElement("span");
        span.textContent = act.task;
        if (cb.checked) span.className = "done-task";
        lbl.append(cb, span);
        li.appendChild(lbl);
        frag.appendChild(li);
      }
    }
    listEl.replaceChildren(frag);
  }

  function renderAnalysis(data) {
    currentAnalysis = data;
    completedMap = {};
    document.getElementById("res-category").textContent = `Category: ${data.category}`;
    document.getElementById("res-pages").textContent = `${data.page_count} page(s)`;
    document.getElementById("overview-heading").textContent = data.title;
    document.getElementById("res-summary").textContent = data.summary;
    document.getElementById("res-disclaimer").textContent = data.disclaimer;

    const dlList = document.getElementById("res-deadlines");
    const dlFrag = document.createDocumentFragment();
    if (!data.deadlines || data.deadlines.length === 0) {
      const li = document.createElement("li");
      li.textContent = "Not specified in the notice.";
      dlFrag.appendChild(li);
    } else {
      for (const d of data.deadlines) {
        const li = document.createElement("li");
        const lbl = document.createElement("span");
        lbl.textContent = d.label;
        const pill = document.createElement("span");
        pill.className = "date-pill";
        pill.textContent = d.date_text;
        li.append(lbl, pill);
        dlFrag.appendChild(li);
      }
    }
    dlList.replaceChildren(dlFrag);

    renderChecklist();

    const docList = document.getElementById("res-docs");
    const docFrag = document.createDocumentFragment();
    const docs = data.required_documents?.length ? data.required_documents : ["Not specified in the notice."];
    for (const item of docs) {
      const li = document.createElement("li");
      li.textContent = item;
      docFrag.appendChild(li);
    }
    docList.replaceChildren(docFrag);

    document.getElementById("res-eligibility").textContent = data.eligibility;
    document.getElementById("res-fees").textContent = data.fees;
    document.getElementById("res-contact").textContent = data.contact_info;

    const warnCard = document.getElementById("warnings-card");
    const combinedWarnings = [...(data.warnings || []), ...(data.needs_verification || [])];
    warnCard.hidden = combinedWarnings.length === 0;
    const warnFrag = document.createDocumentFragment();
    for (const w of combinedWarnings) {
      const li = document.createElement("li");
      li.textContent = w;
      warnFrag.appendChild(li);
    }
    document.getElementById("res-warnings").replaceChildren(warnFrag);

    document.getElementById("qa-history").replaceChildren();
    document.getElementById("res-source").textContent = data.source_text;
    emptyState.hidden = true;
    resultsRegion.hidden = false;
    announce(`Analysis complete: ${data.title}`);
  }

  async function executeAnalyze() {
    inputError.hidden = true;
    retryBtn.hidden = true;
    if (activeController) activeController.abort();
    activeController = new AbortController();

    const lang = langSelect.value;
    let url = "/api/v1/notices/analyze";
    let fetchOpts = { method: "POST", signal: activeController.signal };

    if (mode === "text") {
      const text = textarea.value.trim();
      if (!text) {
        inputError.textContent = "Please paste or type a notice before analyzing.";
        inputError.hidden = false;
        return;
      }
      fetchOpts.headers = { "Content-Type": "application/json" };
      fetchOpts.body = JSON.stringify({ notice_text: text, language: lang });
    } else {
      const f = fileInput.files?.[0];
      const err = validatePdfFile(f);
      if (err) {
        inputError.textContent = err;
        inputError.hidden = false;
        return;
      }
      url = "/api/v1/notices/analyze-pdf";
      const fd = new FormData();
      fd.append("file", f);
      fd.append("language", lang);
      fetchOpts.body = fd;
    }

    lastAction = executeAnalyze;
    analyzeBtn.disabled = true;
    analyzeBtn.textContent = "Analyzing...";
    form.setAttribute("aria-busy", "true");
    announce("Analyzing notice, please wait.");

    try {
      const data = await fetchJson(url, fetchOpts);
      renderAnalysis(data);
    } catch (err) {
      if (err.name !== "AbortError") {
        inputError.textContent = err.message;
        inputError.hidden = false;
        retryBtn.hidden = false;
      }
    } finally {
      analyzeBtn.disabled = false;
      analyzeBtn.textContent = "Analyze Notice";
      form.removeAttribute("aria-busy");
    }
  }

  form.addEventListener("submit", (e) => { e.preventDefault(); void executeAnalyze(); });
  retryBtn.addEventListener("click", () => { if (lastAction) void lastAction(); });

  document.getElementById("reset-checklist-btn").addEventListener("click", () => {
    completedMap = {};
    renderChecklist();
    announce("Checklist reset.");
  });

  document.getElementById("copy-summary-btn").addEventListener("click", async () => {
    if (!currentAnalysis) return;
    try {
      await navigator.clipboard.writeText(formatCopyableSummary(currentAnalysis, completedMap));
      announce("Summary and checklist copied to clipboard.");
    } catch {
      announce("Unable to copy automatically.");
    }
  });

  const qaForm = document.getElementById("qa-form");
  const qaInput = document.getElementById("qa-input");
  const qaSubmit = document.getElementById("qa-submit");
  const qaHistory = document.getElementById("qa-history");
  const qaError = document.getElementById("qa-error");

  async function submitQuestion(q) {
    if (!currentAnalysis || !q.trim()) return;
    qaError.hidden = true;
    qaSubmit.disabled = true;
    qaForm.setAttribute("aria-busy", "true");
    try {
      const res = await fetchJson("/api/v1/notices/ask", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
          notice_text: currentAnalysis.source_text,
          question: q.trim(),
          language: langSelect.value,
        }),
      });
      const turn = document.createElement("div");
      turn.className = "qa-turn";
      const qP = document.createElement("p");
      const strong = document.createElement("strong");
      strong.textContent = `Q: ${q.trim()}`;
      qP.appendChild(strong);
      const aP = document.createElement("p");
      aP.textContent = res.answer;
      turn.append(qP, aP);
      if (res.source_quote) {
        const sP = document.createElement("p");
        sP.className = "hint";
        sP.textContent = `Source: “${res.source_quote}”`;
        turn.appendChild(sP);
      }
      qaHistory.appendChild(turn);
      qaInput.value = "";
      announce("Answer received.");
    } catch (err) {
      qaError.textContent = err.message;
      qaError.hidden = false;
    } finally {
      qaSubmit.disabled = false;
      qaForm.removeAttribute("aria-busy");
    }
  }

  qaForm.addEventListener("submit", (e) => { e.preventDefault(); void submitQuestion(qaInput.value); });
  for (const chip of document.querySelectorAll(".chip-btn")) {
    chip.addEventListener("click", () => { void submitQuestion(chip.dataset.q || ""); });
  }
}

if (typeof document !== "undefined") {
  document.addEventListener("DOMContentLoaded", initApp);
}
