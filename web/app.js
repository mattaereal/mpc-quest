// SPDX-License-Identifier: MIT
// MPC Quest OS Browser Simulator (thin JS host around mpc_quest.wasm)

(function () {
  const SAVE_KEY = "mpc_quest_save_v1";
  const WASM_URL = "mpc_quest.wasm?v=0.4.0";
  const CARTRIDGE_URLS = [
    "../cartridges/01-day-one-beats/cartridge.json",
    "cartridges/01-day-one-beats/cartridge.json",
  ];
  const LCD_W = 320;
  const LCD_H = 240;
  const NUM_BUTTONS = 25;

  // Physical pad index (0..15) -> key label shown on pad face (Row 4 top -> Row 1 bottom)
  const PAD_KEYS = [
    "Z", "X", "C", "V", // Row 1 (Pads 1-4, Cyan)
    "A", "S", "D", "F", // Row 2 (Pads 5-8, Amber)
    "Q", "W", "E", "R", // Row 3 (Pads 9-12, Magenta)
    "1", "2", "3", "4", // Row 4 (Pads 13-16, Lime)
  ];

  // Key detection uses KeyboardEvent.code so Shift + 1..4 always maps cleanly
  const CODE_TO_PAD = {
    KeyZ: 0, KeyX: 1, KeyC: 2, KeyV: 3,
    KeyA: 4, KeyS: 5, KeyD: 6, KeyF: 7,
    KeyQ: 8, KeyW: 9, KeyE: 10, KeyR: 11,
    Digit1: 12, Digit2: 13, Digit3: 14, Digit4: 15,
  };

  // Exact Button enum indices from src/core/types.h
  const CODE_TO_BTN = {
    ShiftLeft: 5,
    ShiftRight: 5,
    KeyJ: 0,
    KeyK: 1,
    KeyL: 2,
    Space: 3,
    Escape: 4,
    Minus: 6,
    Equal: 7,
    Backspace: 13,
    KeyM: 17,
    KeyB: 15,
    KeyH: 16,
    KeyN: 14,
    KeyO: 18,
    KeyP: 20,
    KeyG: 19,
  };

  const PREVENT_DEFAULT_CODES = new Set([
    "Space", "Backspace", "Minus", "Equal", "BracketLeft", "BracketRight",
  ]);

  const ROW_BORDERS = ["#00e5ff", "#ffaa00", "#ff33cc", "#55ff44"];
  const DEFAULT_NAMES = [
    "KICK", "SNARE", "CL HAT", "OP HAT",
    "808 KICK", "CLAP", "ALT HAT", "RIDE",
    "LO TOM", "RIMSHOT", "HI TOM", "PERC",
    "Dm9", "G13", "Cmaj9", "A7",
  ];

  const KNOBS = [
    { id: "knob-vol", valId: "val-vol", idx: 0, squared: true },
    { id: "knob-k1", valId: "val-k1", lblId: "lbl-k1", defaultLbl: "K1 GHOST", idx: 1 },
    { id: "knob-k2", valId: "val-k2", lblId: "lbl-k2", defaultLbl: "K2 BACKING", idx: 2 },
    { id: "knob-k3", valId: "val-k3", lblId: "lbl-k3", defaultLbl: "K3 FILTER", idx: 3 },
  ];

  let wasm = null;
  let audioCtx = null;
  let audioNode = null;
  const padEls = new Array(16);
  const btnEls = new Array(NUM_BUTTONS);
  const heldKeyCodes = new Map(); // code -> { kind: "pad" | "btn", id: number }

  let shiftLatched = false;
  let poweredOff = false;
  let handlingExit = false;
  let activeCartUrl = null;
  let customCartText = null;
  let customCartName = null;
  let toastTimer = null;
  let lastTime = performance.now();

  // Persistent zero-GC resampling buffers for non-44.1 kHz AudioContexts (e.g. 48 kHz)
  const resampL = new Float32Array(2048);
  const resampR = new Float32Array(2048);
  let resampLen = 0;
  let resampPos = 0;

  const canvas = document.getElementById("lcd");
  const ctx = canvas.getContext("2d");
  const imgData = ctx.createImageData(LCD_W, LCD_H);
  const statusEl = document.getElementById("status-line");
  const toastEl = document.getElementById("status-toast");
  const audioBtn = document.getElementById("btn-audio");

  function setStatus(msg) {
    if (statusEl) statusEl.textContent = msg;
  }

  function showToast(msg, durationMs = 2600) {
    setStatus(msg);
    if (!toastEl) return;
    toastEl.textContent = msg;
    toastEl.classList.add("visible");
    if (toastTimer) clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
      toastEl.classList.remove("visible");
      toastTimer = null;
    }, durationMs);
  }

  function setShiftLatched(on) {
    shiftLatched = Boolean(on);
    const shiftBtn = btnEls[5];
    if (shiftBtn) shiftBtn.classList.toggle("latched", shiftLatched);
    if (wasm && !poweredOff) wasm.mq_button_event(5, shiftLatched ? 1 : 0);
  }

  function releaseShiftLatchIfActive() {
    if (shiftLatched) setShiftLatched(false);
  }

  function isPadHeldByKeys(pad) {
    for (const entry of heldKeyCodes.values()) {
      if (entry.kind === "pad" && entry.id === pad) return true;
    }
    return false;
  }

  function isBtnHeldByKeys(btnId) {
    for (const entry of heldKeyCodes.values()) {
      if (entry.kind === "btn" && entry.id === btnId) return true;
    }
    return false;
  }

  function releaseAllHeldKeys() {
    if (heldKeyCodes.size === 0) return;
    const pads = new Set();
    const btns = new Set();
    for (const entry of heldKeyCodes.values()) {
      if (entry.kind === "pad") pads.add(entry.id);
      else if (entry.kind === "btn") btns.add(entry.id);
    }
    heldKeyCodes.clear();

    for (const pad of pads) {
      if (padEls[pad]) padEls[pad].classList.remove("pressed");
      if (wasm && !poweredOff) wasm.mq_pad_event(pad, 0, 0);
    }
    for (const btnId of btns) {
      if (btnEls[btnId]) btnEls[btnId].classList.remove("pressed");
      if (wasm && !poweredOff && !(btnId === 5 && shiftLatched)) {
        wasm.mq_button_event(btnId, 0);
      }
    }
  }

  function buildPadGrid() {
    const grid = document.getElementById("pad-grid");
    grid.innerHTML = "";
    // Physical MPC layout: Row 3 (Pads 13-16) on top, Row 0 (Pads 1-4) on bottom
    for (let row = 3; row >= 0; --row) {
      for (let col = 0; col < 4; ++col) {
        const pad = row * 4 + col;
        const el = document.createElement("button");
        el.className = "pad";
        el.dataset.pad = String(pad);
        el.style.borderColor = ROW_BORDERS[row];
        el.innerHTML =
          `<div class="pad-top"><span>P${pad + 1}</span><span class="pad-key">${PAD_KEYS[pad]}</span></div>` +
          `<div class="pad-name" id="pad-name-${pad}">${DEFAULT_NAMES[pad]}</div>`;

        let isDown = false;
        el.addEventListener("pointerdown", (e) => {
          e.preventDefault();
          ensureAudio();
          if (poweredOff || isDown) return;
          isDown = true;
          el.classList.add("pressed");
          if (wasm) wasm.mq_pad_event(pad, 118, 1);
        });
        const release = () => {
          if (!isDown) return;
          isDown = false;
          el.classList.remove("pressed");
          if (wasm && !poweredOff) wasm.mq_pad_event(pad, 0, 0);
          releaseShiftLatchIfActive();
        };
        el.addEventListener("pointerup", release);
        el.addEventListener("pointercancel", release);
        el.addEventListener("pointerleave", release);
        grid.appendChild(el);
        padEls[pad] = el;
      }
    }
  }

  function ensureAudio() {
    if (audioCtx) {
      if (audioCtx.state === "suspended") audioCtx.resume();
      return;
    }
    const AudioContextCtor = window.AudioContext || window.webkitAudioContext;
    if (!AudioContextCtor) return;
    try {
      audioCtx = new AudioContextCtor({ sampleRate: 44100 });
    } catch (_) {
      audioCtx = new AudioContextCtor();
    }
    const bufSize = 256;
    audioNode = audioCtx.createScriptProcessor(bufSize, 0, 2);
    audioNode.onaudioprocess = (ev) => {
      const outL = ev.outputBuffer.getChannelData(0);
      const outR = ev.outputBuffer.getChannelData(1);
      if (!wasm || poweredOff) {
        outL.fill(0);
        outR.fill(0);
        return;
      }

      const sr = audioCtx.sampleRate;
      if (sr === 44100) {
        wasm.mq_render_audio(bufSize);
        const mem = wasm.memory.buffer;
        outL.set(new Float32Array(mem, wasm.mq_audio_l_ptr(), bufSize));
        outR.set(new Float32Array(mem, wasm.mq_audio_r_ptr(), bufSize));
        return;
      }

      // Resample 44.1 kHz C++ audio to host sample rate (e.g. 48 kHz) via linear interpolation
      const step = 44100 / sr;
      const srcFrames = Math.min(510, Math.ceil(bufSize * 44100 / sr) + 1);
      const reqLen = Math.floor(resampPos + (bufSize - 1) * step) + 2;
      while (resampLen < reqLen && resampLen < resampL.length) {
        const chunk = Math.min(srcFrames, reqLen - resampLen, resampL.length - resampLen);
        if (chunk <= 0) break;
        wasm.mq_render_audio(chunk);
        const mem = wasm.memory.buffer;
        resampL.set(new Float32Array(mem, wasm.mq_audio_l_ptr(), chunk), resampLen);
        resampR.set(new Float32Array(mem, wasm.mq_audio_r_ptr(), chunk), resampLen);
        resampLen += chunk;
      }

      for (let i = 0; i < bufSize; ++i) {
        const p = resampPos + i * step;
        const idx = Math.floor(p);
        const frac = p - idx;
        const idxNext = Math.min(idx + 1, resampLen - 1);
        const l0 = resampL[idx];
        const r0 = resampR[idx];
        outL[i] = l0 + (resampL[idxNext] - l0) * frac;
        outR[i] = r0 + (resampR[idxNext] - r0) * frac;
      }

      resampPos += bufSize * step;
      const drop = Math.floor(resampPos);
      const rem = resampLen - drop;
      if (rem > 0) {
        resampL.copyWithin(0, drop, resampLen);
        resampR.copyWithin(0, drop, resampLen);
        resampLen = rem;
      } else {
        resampLen = 0;
      }
      resampPos -= drop;
    };
    audioNode.connect(audioCtx.destination);
    audioBtn.textContent = "Audio Active";
    audioBtn.classList.add("ready");
  }

  function copyBytesToWasm(bytes) {
    const cap = wasm.mq_io_buf_cap();
    const ptr = wasm.mq_io_buf_ptr();
    const len = Math.min(bytes.length, cap);
    new Uint8Array(wasm.memory.buffer, ptr, len).set(bytes.subarray(0, len));
    return len;
  }

  function readIoString(len) {
    const ptr = wasm.mq_io_buf_ptr();
    return new TextDecoder().decode(new Uint8Array(wasm.memory.buffer, ptr, len));
  }

  function formatKnobPct(knob, v) {
    const norm = v / 127;
    const pct = knob.squared ? norm * norm * 100 : norm * 100;
    return `${Math.round(pct)}%`;
  }

  function pushKnobDefaults() {
    if (!wasm) return;
    for (const k of KNOBS) {
      const el = document.getElementById(k.id);
      const valEl = document.getElementById(k.valId);
      if (!el) continue;
      const v = Number(el.value);
      if (valEl) valEl.textContent = formatKnobPct(k, v);
      wasm.mq_knob_event(k.idx, v);
    }
  }

  function resetKnobLabels() {
    for (const k of KNOBS) {
      if (!k.lblId) continue;
      const lblEl = document.getElementById(k.lblId);
      if (lblEl) lblEl.textContent = k.defaultLbl;
    }
  }

  function updateKnobLabels() {
    if (!wasm || typeof wasm.mq_get_knob_label !== "function") return;
    for (let i = 0; i < 3; ++i) {
      const k = KNOBS[i + 1];
      const el = document.getElementById(k.lblId);
      if (!el) continue;
      const n = wasm.mq_get_knob_label(i);
      const text = n > 0 ? readIoString(n) : k.defaultLbl;
      if (el.textContent !== text) el.textContent = text;
    }
  }

  async function loadCartridgeFromUrl(jsonUrl) {
    try {
      const res = await fetch(jsonUrl);
      if (!res.ok) return false;
      const text = await res.text();
      const bytes = new TextEncoder().encode(text);
      const len = copyBytesToWasm(bytes);
      if (!wasm.mq_load_cartridge(len)) return false;

      activeCartUrl = jsonUrl;
      customCartText = null;
      customCartName = null;

      // Update pad labels from JSON if present
      try {
        const parsed = JSON.parse(text);
        if (Array.isArray(parsed.kit)) {
          parsed.kit.forEach((k) => {
            const el = document.getElementById(`pad-name-${k.pad}`);
            if (el && k.name) el.textContent = k.name;
          });
        }
      } catch (_) {}

      // Fetch WAV samples for all 24 slots (0..15 playable pads + 16..23 backing instruments)
      const baseDir = jsonUrl.slice(0, jsonUrl.lastIndexOf("/") + 1);
      let loadedWavs = 0;
      for (let p = 0; p < 24; ++p) {
        const pathLen = wasm.mq_get_pad_sample_path(p);
        if (pathLen > 0) {
          const relPath = readIoString(pathLen);
          try {
            const wRes = await fetch(baseDir + relPath);
            if (wRes.ok) {
              const wavBytes = new Uint8Array(await wRes.arrayBuffer());
              const wLen = copyBytesToWasm(wavBytes);
              if (wasm.mq_load_pad_wav(p, wLen)) loadedWavs++;
            }
          } catch (_) {}
        }
      }
      wasm.mq_finalize_kit();
      refreshPadLabels();
      setStatus(`Loaded cartridge (${loadedWavs} studio WAVs + Rhodes backing). Tap any pad or press Space!`);
      return true;
    } catch (_) {
      return false;
    }
  }

  async function loadActiveCartridge() {
    if (customCartText && wasm) {
      const len = copyBytesToWasm(new TextEncoder().encode(customCartText));
      if (wasm.mq_load_cartridge(len)) {
        wasm.mq_finalize_kit();
        refreshPadLabels();
        setStatus(`Loaded custom cartridge: ${customCartName}`);
        return true;
      }
    }
    if (activeCartUrl && (await loadCartridgeFromUrl(activeCartUrl))) {
      return true;
    }
    for (const url of CARTRIDGE_URLS) {
      if (await loadCartridgeFromUrl(url)) return true;
    }
    return false;
  }

  function refreshPadLabels() {
    if (!wasm || typeof wasm.mq_get_physical_pad_label !== "function") return;
    for (let p = 0; p < 16; ++p) {
      const n = wasm.mq_get_physical_pad_label(p);
      const el = document.getElementById(`pad-name-${p}`);
      if (el && n > 0) el.textContent = readIoString(n);
    }
    const lb = document.getElementById("btn-layout");
    if (lb && typeof wasm.mq_get_layout === "function") {
      lb.textContent = wasm.mq_get_layout() === 1 ? "Layout: Mirrored" : "Layout: Standard";
    }
  }

  function restoreSave() {
    const raw = localStorage.getItem(SAVE_KEY);
    if (!raw || !wasm) return;
    const bytes = new TextEncoder().encode(raw);
    const len = copyBytesToWasm(bytes);
    wasm.mq_load_save(len);
    refreshPadLabels();
  }

  function persistSaveIfDirty() {
    if (!wasm || typeof wasm.mq_consume_save_dirty !== "function") return false;
    if (!wasm.mq_consume_save_dirty()) return false;
    const len = wasm.mq_export_save();
    if (len > 0) {
      localStorage.setItem(SAVE_KEY, readIoString(len));
    }
    return true;
  }

  function clearAllLeds() {
    for (let p = 0; p < 16; ++p) {
      const el = padEls[p];
      if (!el) continue;
      el.style.background = "#20242f";
      el.style.boxShadow = "none";
      el.classList.remove("pressed");
    }
    for (let id = 0; id < NUM_BUTTONS; ++id) {
      const btnEl = btnEls[id];
      if (!btnEl) continue;
      btnEl.classList.remove("led-on", "pressed", "latched");
      btnEl.style.removeProperty("--led-alpha");
    }
  }

  function updatePadLedVisuals() {
    const ptr = wasm.mq_get_pad_leds();
    const leds = new Uint8Array(wasm.memory.buffer, ptr, 48);
    for (let p = 0; p < 16; ++p) {
      const r = leds[p * 3 + 0];
      const g = leds[p * 3 + 1];
      const b = leds[p * 3 + 2];
      const el = padEls[p];
      if (!el) continue;
      const lum = Math.max(r, g, b);
      if (lum > 10) {
        el.style.background = `rgb(${Math.min(255, 24 + r * 0.72)}, ${Math.min(255, 28 + g * 0.72)}, ${Math.min(255, 36 + b * 0.72)})`;
        el.style.boxShadow = `0 0 ${Math.round(lum / 12)}px rgba(${r}, ${g}, ${b}, 0.75), inset 0 0 12px rgba(${r}, ${g}, ${b}, 0.45)`;
      } else {
        el.style.background = "#20242f";
        el.style.boxShadow = "none";
      }
    }
  }

  function updateButtonLeds() {
    if (!wasm || typeof wasm.mq_get_button_leds !== "function") return;
    const ptr = wasm.mq_get_button_leds();
    if (!ptr) return;
    const leds = new Uint8Array(wasm.memory.buffer, ptr, NUM_BUTTONS);
    for (let id = 0; id < NUM_BUTTONS; ++id) {
      const btnEl = btnEls[id];
      if (!btnEl) continue;
      const val = leds[id];
      btnEl.classList.toggle("led-on", val > 30);
      if (val > 30) {
        btnEl.style.setProperty("--led-alpha", (val / 255).toFixed(2));
      } else {
        btnEl.style.removeProperty("--led-alpha");
      }
    }
  }

  function drawPowerOffScreen() {
    ctx.fillStyle = "#06080d";
    ctx.fillRect(0, 0, LCD_W, LCD_H);
    ctx.fillStyle = "#62708c";
    ctx.font = "bold 14px monospace";
    ctx.textAlign = "center";
    ctx.fillText("POWERED OFF", LCD_W / 2, LCD_H / 2 - 8);
    ctx.fillStyle = "#434f68";
    ctx.font = "11px sans-serif";
    ctx.fillText("Click PWR to boot MPC Quest OS", LCD_W / 2, LCD_H / 2 + 14);
  }

  async function restartSystem(toastMsg) {
    if (!wasm || handlingExit) return;
    handlingExit = true;
    try {
      releaseAllHeldKeys();
      shiftLatched = false;
      if (btnEls[5]) btnEls[5].classList.remove("latched");
      poweredOff = false;
      resampLen = 0;
      resampPos = 0;

      wasm.mq_init();
      restoreSave();
      pushKnobDefaults();
      resetKnobLabels();
      showToast(toastMsg);

      const ok = await loadActiveCartridge();
      if (!ok) {
        setStatus(`${toastMsg} (built-in synth kit)`);
      }
    } finally {
      handlingExit = false;
    }
  }

  async function bootFromPowerOff() {
    if (!poweredOff) return;
    await restartSystem("Powering on MPC Quest OS...");
  }

  async function handleExitAction(action) {
    if (!wasm || action === 0) return;
    persistSaveIfDirty();
    if (typeof wasm.mq_clear_exit_action === "function") {
      wasm.mq_clear_exit_action();
    }

    if (action === 3) {
      releaseAllHeldKeys();
      shiftLatched = false;
      poweredOff = true;
      resampLen = 0;
      resampPos = 0;
      clearAllLeds();
      resetKnobLabels();
      drawPowerOffScreen();
      showToast("MPC Quest OS powered off — click PWR to boot");
      return;
    }

    if (action === 4) {
      await restartSystem("Switched to Stock MPC App (simulated in browser)");
      return;
    }

    const msg = action === 1
      ? "Returned to MP Selector (simulated) — restarted"
      : "System rebooted";
    await restartSystem(msg);
  }

  function frameLoop(now) {
    const dt = Math.min(0.05, Math.max(0.001, (now - lastTime) / 1000));
    lastTime = now;

    if (wasm && !poweredOff && !handlingExit) {
      wasm.mq_tick(dt);
      if (typeof wasm.mq_get_exit_action === "function") {
        const action = wasm.mq_get_exit_action();
        if (action !== 0) {
          handleExitAction(action);
          requestAnimationFrame(frameLoop);
          return;
        }
      }

      const rgbaPtr = wasm.mq_render_rgba();
      imgData.data.set(new Uint8ClampedArray(wasm.memory.buffer, rgbaPtr, LCD_W * LCD_H * 4));
      ctx.putImageData(imgData, 0, 0);
      updatePadLedVisuals();
      updateButtonLeds();
      updateKnobLabels();

      if (persistSaveIfDirty()) {
        refreshPadLabels();
      }
    }
    requestAnimationFrame(frameLoop);
  }

  function bindControls() {
    audioBtn.addEventListener("click", ensureAudio);

    const layoutBtn = document.getElementById("btn-layout");
    if (layoutBtn) {
      layoutBtn.addEventListener("click", () => {
        ensureAudio();
        if (wasm && !poweredOff && typeof wasm.mq_toggle_layout === "function") {
          wasm.mq_toggle_layout();
          refreshPadLabels();
        }
      });
    }

    document.querySelectorAll("[data-btn]").forEach((btnEl) => {
      const id = Number(btnEl.dataset.btn);
      if (id >= 0 && id < NUM_BUTTONS) btnEls[id] = btnEl;

      let isDown = false;
      btnEl.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        ensureAudio();

        if (poweredOff) {
          if (id === 24) bootFromPowerOff();
          return;
        }

        if (id === 5) {
          if (isDown) return;
          isDown = true;
          btnEl.classList.add("pressed");
          setShiftLatched(!shiftLatched);
          return;
        }

        if (isDown) return;
        isDown = true;
        btnEl.classList.add("pressed");
        if (wasm) wasm.mq_button_event(id, 1);
      });

      const release = () => {
        if (!isDown) return;
        isDown = false;
        btnEl.classList.remove("pressed");
        if (id === 5) return; // SHIFT stays latched until next pad/button click or second SHIFT click
        if (wasm && !poweredOff) wasm.mq_button_event(id, 0);
        releaseShiftLatchIfActive();
      };
      btnEl.addEventListener("pointerup", release);
      btnEl.addEventListener("pointercancel", release);
      btnEl.addEventListener("pointerleave", release);
    });

    document.getElementById("enc-left").addEventListener("click", () => {
      ensureAudio();
      if (wasm && !poweredOff) wasm.mq_encoder_event(-1);
    });
    document.getElementById("enc-right").addEventListener("click", () => {
      ensureAudio();
      if (wasm && !poweredOff) wasm.mq_encoder_event(1);
    });

    KNOBS.forEach((k) => {
      const el = document.getElementById(k.id);
      const valEl = document.getElementById(k.valId);
      if (!el) return;
      el.addEventListener("input", () => {
        ensureAudio();
        const v = Number(el.value);
        if (valEl) valEl.textContent = formatKnobPct(k, v);
        if (wasm && !poweredOff) wasm.mq_knob_event(k.idx, v);
      });
    });

    document.getElementById("cart-file").addEventListener("change", async (e) => {
      const file = e.target.files && e.target.files[0];
      if (!file || !wasm) return;
      ensureAudio();
      if (poweredOff) await bootFromPowerOff();
      const text = await file.text();
      const len = copyBytesToWasm(new TextEncoder().encode(text));
      if (wasm.mq_load_cartridge(len)) {
        wasm.mq_finalize_kit();
        customCartText = text;
        customCartName = file.name;
        activeCartUrl = null;
        refreshPadLabels();
        showToast(`Loaded custom cartridge: ${file.name}`);
      } else {
        showToast(`Invalid cartridge.json: ${file.name}`);
      }
    });

    document.getElementById("btn-reset-save").addEventListener("click", () => {
      localStorage.removeItem(SAVE_KEY);
      if (wasm) {
        const empty = new TextEncoder().encode("{}");
        wasm.mq_load_save(copyBytesToWasm(empty));
        refreshPadLabels();
      }
      showToast("Save data cleared.");
    });

    window.addEventListener("keydown", (e) => {
      if (e.repeat || e.ctrlKey || e.metaKey || e.altKey || !wasm) return;
      const code = e.code;

      if (code in CODE_TO_PAD) {
        e.preventDefault();
        ensureAudio();
        if (poweredOff) return;
        const pad = CODE_TO_PAD[code];
        if (!heldKeyCodes.has(code)) {
          heldKeyCodes.set(code, { kind: "pad", id: pad });
          if (padEls[pad]) padEls[pad].classList.add("pressed");
          wasm.mq_pad_event(pad, 118, 1);
        }
      } else if (code in CODE_TO_BTN) {
        if (PREVENT_DEFAULT_CODES.has(code)) e.preventDefault();
        ensureAudio();
        if (poweredOff) return;
        const btnId = CODE_TO_BTN[code];
        if (!heldKeyCodes.has(code)) {
          const alreadyHeld = isBtnHeldByKeys(btnId);
          heldKeyCodes.set(code, { kind: "btn", id: btnId });
          if (btnId === 5 && shiftLatched) {
            shiftLatched = false;
            if (btnEls[5]) btnEls[5].classList.remove("latched");
          }
          if (btnEls[btnId]) btnEls[btnId].classList.add("pressed");
          if (!alreadyHeld) wasm.mq_button_event(btnId, 1);
        }
      } else if (code === "BracketLeft") {
        e.preventDefault();
        ensureAudio();
        if (!poweredOff) wasm.mq_encoder_event(-1);
      } else if (code === "BracketRight") {
        e.preventDefault();
        ensureAudio();
        if (!poweredOff) wasm.mq_encoder_event(1);
      }
    });

    window.addEventListener("keyup", (e) => {
      const code = e.code;
      const held = heldKeyCodes.get(code);
      if (held) {
        heldKeyCodes.delete(code);
        if (held.kind === "pad") {
          if (!isPadHeldByKeys(held.id)) {
            if (padEls[held.id]) padEls[held.id].classList.remove("pressed");
            if (wasm && !poweredOff) {
              wasm.mq_pad_event(held.id, 0, 0);
              releaseShiftLatchIfActive();
            }
          }
        } else if (held.kind === "btn") {
          if (!isBtnHeldByKeys(held.id)) {
            if (btnEls[held.id]) btnEls[held.id].classList.remove("pressed");
            if (wasm && !poweredOff && !(held.id === 5 && shiftLatched)) {
              wasm.mq_button_event(held.id, 0);
              if (held.id !== 5) releaseShiftLatchIfActive();
            }
          }
        }
      } else if (wasm && !poweredOff) {
        if (code in CODE_TO_PAD) {
          const pad = CODE_TO_PAD[code];
          if (padEls[pad]) padEls[pad].classList.remove("pressed");
          wasm.mq_pad_event(pad, 0, 0);
          releaseShiftLatchIfActive();
        } else if (code in CODE_TO_BTN) {
          const btnId = CODE_TO_BTN[code];
          if (btnEls[btnId]) btnEls[btnId].classList.remove("pressed");
          if (!(btnId === 5 && shiftLatched)) {
            wasm.mq_button_event(btnId, 0);
            if (btnId !== 5) releaseShiftLatchIfActive();
          }
        }
      }
    });

    window.addEventListener("blur", releaseAllHeldKeys);
    document.addEventListener("visibilitychange", () => {
      if (document.hidden) releaseAllHeldKeys();
    });
  }

  async function boot() {
    buildPadGrid();
    bindControls();
    try {
      const resp = await fetch(WASM_URL);
      if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
      const bytes = await resp.arrayBuffer();
      const { instance } = await WebAssembly.instantiate(bytes, {});
      wasm = instance.exports;
      wasm.mq_init();
      restoreSave();
      pushKnobDefaults();

      const ok = await loadActiveCartridge();
      if (!ok) {
        setStatus("Running built-in Day One Beats cartridge (synth drums). Click Enable Audio or tap a pad!");
      }
      requestAnimationFrame(frameLoop);
    } catch (err) {
      setStatus(`Failed to load mpc_quest.wasm (${err.message}). Run python3 tools/build.py web first.`);
    }
  }

  boot();
})();
