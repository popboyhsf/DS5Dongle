// The upstream language picker mirrors its active language to <html lang>.
(async () => {
  const root = document.getElementById("root");
  const section = document.createElement("section");
  section.className = "ds5-rtss";
  section.setAttribute("aria-label", "RTSS");
  section.innerHTML = `
    <h3>RTSS</h3><label for="rtss-template"></label>
    <input id="rtss-template" maxlength="120" autocomplete="off" disabled>
    <small></small><output></output>
    <button type="button" disabled></button><span role="status"></span>
    <label class="ds5-startup"><input id="ds5-startup" type="checkbox" disabled><span></span></label>
    <small id="ds5-startup-message" role="status"></small>`;
  const input = section.querySelector("input");
  const button = section.querySelector("button");
  const output = section.querySelector("output");
  const status = section.querySelector('[role="status"]');
  const startup = section.querySelector("#ds5-startup");
  const startupLabel = section.querySelector(".ds5-startup span");
  const startupMessage = section.querySelector("#ds5-startup-message");
  let startupFeedback = "";
  function startupNotice(key) {
    startupFeedback = key;
    startupMessage.textContent = copy()[key] || "";
  }
  const base = "/api/rtss/";
  const headers = {"X-DS5-Settings":"1", "Content-Type":"text/plain;charset=UTF-8"};
  const locales = await fetch("/rtss-locales.json").then(r => r.json());
  const aliases = new Map();
  for (const copy of Object.values(locales)) {
    copy.tokens.forEach((word, index) => aliases.set(word, index));
  }
  let lang, feedback = "";
  const copy = () => locales[lang];
  function substitute(text, values) {
    return text.replace(/\{([^{}]+)\}/gu, (match, name) =>
      aliases.has(name) ? values[aliases.get(name)] : match);
  }
  function preview() {
    const example = substitute(input.value, ["90%", "90", "charging"]);
    output.textContent = copy().example + " · " + (example || "DualSense 90% (charging)");
  }
  function translateTokens() {
    const translated = substitute(input.value, copy().tokens.map(word => "{" + word + "}"));
    if (translated.length <= input.maxLength) input.value = translated;
  }
  function message(key) {
    feedback = key;
    status.textContent = copy()[key] || "";
  }
  async function post(path, body) {
    const r = await fetch(base + path, {method:"POST", headers, body});
    if (!r.ok) throw Error(r.status);
  }
  let requestedLanguage, syncedLanguage, sendingLanguage = false;
  async function syncTrayLanguage() {
    if (sendingLanguage || !requestedLanguage || requestedLanguage === syncedLanguage) return;
    sendingLanguage = true;
    try {
      while (requestedLanguage !== syncedLanguage) {
        const code = requestedLanguage;
        const response = await fetch("/api/tray/language", {
          method: "POST", headers, body: code, keepalive: true
        });
        if (!response.ok) throw Error(response.status);
        syncedLanguage = code;
      }
    } catch {
      setTimeout(syncTrayLanguage, 3000);
    } finally {
      sendingLanguage = false;
    }
  }
  function refreshLanguage() {
    const tag = (document.documentElement.lang || root.querySelector(".language-select")?.value || "").toLowerCase();

    const next = Object.hasOwn(locales, tag.split("-")[0]) ? tag.split("-")[0] : "en";
    if (tag && requestedLanguage !== next) {
      requestedLanguage = next;
      syncTrayLanguage();
    }
    if (next === lang) return;
    lang = next;
    translateTokens();
    section.lang = lang;
    section.querySelector("label").textContent = copy().label;
    section.querySelector("small").textContent = copy().hint;
    input.placeholder = "{" + copy().tokens[0] + "} [{" + copy().tokens[2] + "}]";
    output.setAttribute("aria-label", copy().example);
    button.textContent = copy().save;
    startupLabel.textContent = copy().startup;
    startupNotice(startupFeedback);
    message(feedback);
    preview();
  }
  function mount() {
    refreshLanguage();
    const panel = root.querySelector(".content-grid .side-panel");
    if (panel && section.parentNode !== panel) panel.append(section);
  }
  new MutationObserver(refreshLanguage).observe(document.documentElement, {attributes:true, attributeFilter:["lang"]});
  new MutationObserver(mount).observe(root, {childList:true, subtree:true});
  mount();
  async function loadStartup() {
    try {
      const response = await fetch("/api/startup", {cache:"no-store"});
      if (!response.ok) throw Error(response.status);
      const state = await response.text();
      startup.checked = state === "true";
      startup.indeterminate = state === "other";
      startupNotice(startup.indeterminate ? "startupOther" : "");
      startup.disabled = false;
    } catch { startupNotice("startupLoadError"); }
  }
  startup.addEventListener("change", async () => {
    const enabled = startup.checked;
    startup.disabled = true;
    try {
      const response = await fetch("/api/startup", {method:"POST", headers, body:String(enabled)});
      if (!response.ok) throw Error(String(response.status));
      startupNotice(enabled ? "startupOn" : "startupOff");
      startup.disabled = false;
    } catch (err) {
      await loadStartup();
      if (!startup.disabled) startupNotice(err.message === "422" ? "startupLongPath" : "startupSaveError");
    }
  });
  loadStartup();
  input.addEventListener("input", () => { preview(); message(""); });
  async function save() {
    button.disabled = true;
    try {
      await post("template", input.value);
      message("saved");
    } catch { message("saveError"); }
    finally { button.disabled = false; }
  }
  button.addEventListener("click", save);
  input.addEventListener("keydown", e => {
    if (e.key === "Enter" && !e.isComposing && !button.disabled) { e.preventDefault(); save(); }
  });
  try {
    const response = await fetch(base + "template", {cache:"no-store"});
    if (!response.ok) throw Error(response.status);
    input.value = await response.text();
    translateTokens();
    input.disabled = button.disabled = false;
    preview();
  } catch { message("loadError"); }
})();
