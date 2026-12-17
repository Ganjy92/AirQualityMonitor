"use strict";

// AirMonitor dashboard frontend.
//
// Vanilla JS: fetches the REST API, renders metric cards, insights, charts
// and diagnostics. Handles theme toggle, auto-refresh, timeouts and graceful
// degradation when Chart.js / CDN is unavailable.

const API_BASE = "api/v1";
const REFRESH_MS = 5000;          // current values + status
const HISTORY_REFRESH_MS = 60000; // history (new sample every 5 min)

// kind: "raw" = physical value, "indicator" = 0 good / 1 attention / 2 bad
const METRIC_META = {
    temperature: { icon: "bi-thermometer-half", unit: "°C", label: "Temperatura", kind: "raw" },
    humidity: { icon: "bi-droplet", unit: "%", label: "Umidità", kind: "raw" },
    dewPoint: { icon: "bi-snow", unit: "°C", label: "Punto di rugiada", kind: "raw" },
    absoluteHumidity: { icon: "bi-water", unit: "g/m³", label: "Umidità assoluta", kind: "raw" },
    pressure: { icon: "bi-speedometer2", unit: "hPa", label: "Pressione", kind: "raw" },
    co2: { icon: "bi-cloud", unit: "ppm", label: "CO2", kind: "raw" },
    eco2: { icon: "bi-cloud-haze", unit: "ppm", label: "eCO2", kind: "raw" },
    tvoc: { icon: "bi-cloud-haze2", unit: "ppb", label: "TVOC", kind: "raw" },
    pm25: { icon: "bi-wind", unit: "µg/m³", label: "PM2.5", kind: "raw" },
    illuminance: { icon: "bi-brightness-high", unit: "lux", label: "Illuminazione", kind: "raw" },
    mq135: { icon: "bi-activity", unit: "", label: "Indice MQ135", kind: "raw" },
    surfaceTemperature: { icon: "bi-bricks", unit: "°C", label: "Temp. superficie muro", kind: "raw" },
    surfaceHumidity: { icon: "bi-moisture", unit: "%", label: "Umidità superficie muro", kind: "raw" },
    calculatedSurfaceHumidity: { icon: "bi-moisture", unit: "%", label: "Umidità superficie (calcolata)", kind: "raw" },
    comfort: { icon: "bi-emoji-smile", unit: "", label: "Comfort", kind: "indicator" },
    ventilation: { icon: "bi-fan", unit: "", label: "Ventilazione", kind: "indicator" },
    moldRisk: { icon: "bi-bug", unit: "", label: "Rischio muffa", kind: "indicator" },
    condensationRisk: { icon: "bi-cloud-fog", unit: "", label: "Rischio condensa", kind: "indicator" },
};

const INDICATOR_TEXT = ["Buono", "Attenzione", "Critico"];

// Metrics stored in the history (raw ones only).
const DERIVED_RAW = ["dewPoint", "absoluteHumidity", "calculatedSurfaceHumidity"];
const HISTORY_METRICS = Object.keys(METRIC_META).filter(
    (k) => METRIC_META[k].kind === "raw" && !DERIVED_RAW.includes(k)
);

// Metrics a remote device can be promoted to feed (tag = metric key).
const PROMOTABLE = {
    surfaceTemperature: { use: "Usa come temperatura superficiale" },
    surfaceHumidity: { use: "Usa come umidità superficiale" },
};

// What the mold risk is based on (current.moldRiskBasis).
const MOLD_BASIS_TEXT = {
    room: "Rischio muffa stimato dall'umidità dell'ambiente: promuovi un sensore del muro per una stima più precisa.",
    surfaceCalculated: "Rischio muffa calcolato sull'umidità alla superficie del muro, ricavata dalla sua temperatura.",
    surfaceMeasured: "Rischio muffa calcolato sull'umidità misurata alla superficie del muro.",
};

let chart = null;
let currentRange = 24; // hours
let currentMetric = "temperature";
let lastHistory = null;
let lastHistoryFetch = 0;
let dragging = false; // no re-render while a card is dragged
let lastRemote = null; // for the hints of the empty wall slots

// ---- Fetch helpers -------------------------------------------------------

async function api(path, options) {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 8000);
    try {
        const res = await fetch(API_BASE + "/" + path,
            Object.assign({ signal: controller.signal, cache: "no-store" }, options || {}));
        if (!res.ok) {
            let msg = "HTTP " + res.status;
            try { msg = (await res.json()).error || msg; } catch (e) { /* not JSON */ }
            throw new Error(msg);
        }
        return await res.json();
    } catch (e) {
        console.warn("API request failed:", path, e.message);
        return null;
    } finally {
        clearTimeout(timeout);
    }
}

// ---- Rendering -----------------------------------------------------------

function el(tag, cls, html) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (html != null) e.innerHTML = html;
    return e;
}

function isNum(v) {
    return typeof v === "number" && isFinite(v);
}

function fmt(value, unit) {
    if (!isNum(value)) return "—";
    return value.toFixed(1) + (unit ? " " + unit : "");
}

function fmtMetric(key, m) {
    const meta = METRIC_META[key];
    if (!m || !isNum(m.value)) return "—";
    if (meta.kind === "indicator") return INDICATOR_TEXT[Math.round(m.value)] || "—";
    return fmt(m.value, meta.unit);
}

function qualityClass(key, m) {
    const meta = METRIC_META[key];
    if (!m || m.status !== "valid" || !isNum(m.value) || meta.kind !== "indicator") {
        return "quality-neutral";
    }
    if (m.value < 1) return "quality-good";
    if (m.value < 2) return "quality-warn";
    return "quality-bad";
}

function statusBadge(status) {
    if (status === "valid") return '<span class="status-badge status-valid ms-auto">OK</span>';
    if (status === "stale") return '<span class="status-badge status-stale ms-auto">vecchio</span>';
    return '<span class="status-badge status-invalid ms-auto">n/d</span>';
}

function renderCards(current, remote, promotions) {
    const container = document.getElementById("metric-cards");
    container.innerHTML = "";
    if (current && current.metrics) renderLocalCards(container, current);
    if (remote && remote.devices) renderRemoteCards(container, remote, promotions);
}

function renderLocalCards(container, current) {
    for (const key of Object.keys(METRIC_META)) {
        const m = current.metrics[key];
        if (!m) continue; // metric not provided by any sensor
        const meta = METRIC_META[key];
        const detail = key === "moldRisk" ? current.moldRiskDetail : null;
        // The mold card carries its parameters: give it a full row on phones.
        const card = el("div", detail ? "col-12 col-md-8 col-lg-6" : "col-6 col-md-4 col-lg-3");
        card.innerHTML = `
            <div class="metric-card">
                <div class="d-flex align-items-center mb-2">
                    <span class="icon"><i class="bi ${meta.icon}"></i></span>
                    <span class="quality-dot ${qualityClass(key, m)} ms-2"></span>
                    ${statusBadge(m.status)}
                </div>
                <div class="value">${fmtMetric(key, m)}</div>
                <div class="name">${meta.label}</div>
            </div>`;
        if (detail) card.querySelector(".metric-card").appendChild(moldDetail(detail, current.moldRiskBasis));
        container.appendChild(card);
    }
}

// Mold risk parameters: the humidity used against its threshold, and how
// long it has stayed above it against the persistence that makes it critical.
const MOLD_SOURCE_TEXT = {
    room: "umidità ambiente",
    surfaceCalculated: "umidità al muro (calcolata)",
    surfaceMeasured: "umidità al muro (misurata)",
};

function fmtHours(h) {
    if (!isNum(h)) return "—";
    if (h < 1) return Math.round(h * 60) + " min";
    return h.toFixed(1) + " h";
}

function meterRow(label, valueText, fraction, level) {
    const row = el("div", "mold-row");
    row.innerHTML = `
        <div class="mold-row-head"><span class="mold-label"></span><span class="mold-val"></span></div>
        <div class="mold-meter"><div class="mold-meter-fill quality-${level}"></div></div>`;
    row.querySelector(".mold-label").textContent = label;
    row.querySelector(".mold-val").textContent = valueText;
    row.querySelector(".mold-meter-fill").style.width = Math.max(0, Math.min(1, fraction)) * 100 + "%";
    return row;
}

function moldDetail(d, basis) {
    const box = el("div", "mold-detail");
    const above = isNum(d.humidity) && isNum(d.threshold) && d.humidity >= d.threshold;
    const margin = isNum(d.humidity) && isNum(d.threshold) ? d.humidity - d.threshold : NaN;

    // Humidity on a 0..100 % scale, with a tick at the threshold.
    const hum = meterRow(MOLD_SOURCE_TEXT[basis] || "umidità",
        `${fmt(d.humidity, "%")} / soglia ${isNum(d.threshold) ? d.threshold.toFixed(0) : "—"} %`,
        (d.humidity || 0) / 100, above ? "warn" : "good");
    if (isNum(d.threshold)) {
        const tick = el("div", "mold-meter-tick");
        tick.style.left = Math.min(100, d.threshold) + "%";
        hum.querySelector(".mold-meter").appendChild(tick);
    }
    box.appendChild(hum);

    // Time above the threshold against the persistence limit.
    const critical = above && d.hoursAbove >= d.persistenceHours;
    const timeText = above
        ? `${fmtHours(d.hoursAbove)} / ${fmtHours(d.persistenceHours)}`
        : `0 / ${fmtHours(d.persistenceHours)}`;
    box.appendChild(meterRow("tempo sopra soglia", timeText,
        d.persistenceHours > 0 ? d.hoursAbove / d.persistenceHours : 0,
        critical ? "bad" : above ? "warn" : "good"));

    // One line that says what it means.
    let note;
    if (!above) {
        note = isNum(margin) ? `${Math.abs(margin).toFixed(1)} punti sotto la soglia: nessun rischio.` : "";
    } else if (critical) {
        note = `Sopra soglia da oltre ${fmtHours(d.persistenceHours)}: condizioni favorevoli alla muffa.`;
    } else {
        note = `${margin.toFixed(1)} punti sopra la soglia: diventa critico tra ` +
            `${fmtHours(d.persistenceHours - d.hoursAbove)} se non scende.`;
    }
    if (note) box.appendChild(el("div", "mold-note")).textContent = note;
    return box;
}

// Remote values are generic: shown as they arrive (name, value, unit).
// Strings come from other devices, so they are inserted as text only.
function fmtRemote(value, unit) {
    if (!isNum(value)) return "—";
    const v = Math.abs(value) >= 100 || Number.isInteger(value) ? value.toFixed(0) : value.toFixed(1);
    return v + (unit ? " " + unit : "");
}

function promotedDevice(promotions, metric) {
    const p = (promotions || []).find((x) => x.metric === metric);
    return p ? p.device : null;
}

// A value tagged with a promotable metric can be dragged onto its wall slot
// (mouse: the whole card; touch: the grip, so the card still scrolls the
// page), or promoted with its button.
function renderRemoteCards(container, remote, promotions) {
    for (const dev of remote.devices) {
        for (const s of dev.sensors || []) {
            const promotable = s.tag && PROMOTABLE[s.tag];
            const promoted = promotable && promotedDevice(promotions, s.tag) === dev.device;
            const card = el("div", "col-6 col-md-4 col-lg-3");
            card.innerHTML = `
                <div class="metric-card remote">
                    <div class="d-flex align-items-center mb-2">
                        <span class="icon"><i class="bi bi-broadcast"></i></span>
                        ${statusBadge(dev.status)}
                    </div>
                    <div class="value"></div>
                    <div class="name"></div>
                    <div class="remote-badge" title="Sensore remoto">
                        <i class="bi bi-broadcast-pin"></i><span></span>
                    </div>
                </div>`;
            const box = card.querySelector(".metric-card");
            card.querySelector(".value").textContent = fmtRemote(s.value, s.unit);
            card.querySelector(".name").textContent = s.name;
            card.querySelector(".remote-badge span").textContent = "remoto · " + dev.device;
            card.querySelector(".remote-badge").title =
                `Sensore remoto "${dev.device}", aggiornato ${dev.ageSeconds}s fa`;

            if (s.tag) {
                const tag = el("div", "tag-badge" + (promoted ? " promoted" : ""));
                tag.innerHTML = `<i class="bi ${promoted ? "bi-pin-angle-fill" : "bi-tag"}"></i><span></span>`;
                const label = METRIC_META[s.tag] ? METRIC_META[s.tag].label : s.tag;
                tag.querySelector("span").textContent = promoted ? "in uso · " + label : label;
                box.appendChild(tag);
            }
            if (promotable && !promoted) {
                box.classList.add("draggable");
                box.title = "Trascina sul pannello \"Superficie del muro\"";
                const grip = el("span", "drag-handle", '<i class="bi bi-grip-vertical"></i>');
                grip.title = "Tieni premuto e trascina su \"Superficie del muro\"";
                box.querySelector(".d-flex").insertBefore(grip, box.querySelector(".d-flex").firstChild);
                makeDraggable(box, grip, s.tag, dev.device);
                const btn = el("button", "btn btn-outline-secondary btn-sm promote-btn");
                btn.type = "button";
                btn.innerHTML = '<i class="bi bi-pin-angle"></i> ';
                btn.appendChild(document.createTextNode(promotable.use));
                btn.addEventListener("click", () => promote(s.tag, dev.device));
                box.appendChild(btn);
            }
            container.appendChild(card);
        }
    }
}

// ---- Drag and drop ---------------------------------------------------------
// Pointer events instead of HTML5 drag and drop: iOS Safari does not drag
// page elements, pointer events work the same with mouse, finger and pen.

const DRAG_THRESHOLD_PX = 6;
const AUTOSCROLL_EDGE_PX = 70;

function makeDraggable(box, grip, tag, device) {
    box.addEventListener("pointerdown", (e) => {
        const onGrip = grip.contains(e.target);
        if (e.pointerType === "mouse" ? e.button !== 0 : !onGrip) return; // touch: grip only
        if (e.target.closest("button")) return;
        e.preventDefault();
        startDrag(e, box, tag, device);
    });
}

function startDrag(e, box, tag, device) {
    const startX = e.clientX;
    const startY = e.clientY;
    const rect = box.getBoundingClientRect();
    let ghost = null;
    let over = null;
    let lastY = startY;
    let scrollTimer = null;

    const slotAt = (x, y) => {
        const hit = document.elementFromPoint(x, y);
        const slot = hit && hit.closest(".wall-slot");
        return slot && slot.dataset.metric === tag ? slot : null;
    };
    const begin = () => {
        dragging = true;
        ghost = box.cloneNode(true);
        ghost.classList.add("drag-ghost");
        ghost.style.width = rect.width + "px";
        ghost.style.height = rect.height + "px";
        document.body.appendChild(ghost);
        box.classList.add("drag-source");
        document.querySelectorAll(`.wall-slot[data-metric="${tag}"]`)
            .forEach((slot) => slot.classList.add("drop-ready"));
        // Keep scrolling while the finger rests near the top/bottom edge.
        scrollTimer = setInterval(() => {
            if (lastY < AUTOSCROLL_EDGE_PX) window.scrollBy(0, -12);
            else if (lastY > window.innerHeight - AUTOSCROLL_EDGE_PX) window.scrollBy(0, 12);
        }, 16);
    };
    const move = (ev) => {
        if (ev.pointerId !== e.pointerId) return;
        lastY = ev.clientY;
        if (!ghost) {
            if (Math.hypot(ev.clientX - startX, ev.clientY - startY) < DRAG_THRESHOLD_PX) return;
            begin();
        }
        ev.preventDefault();
        ghost.style.transform =
            `translate(${rect.left + ev.clientX - startX}px, ${rect.top + ev.clientY - startY}px)`;
        const slot = slotAt(ev.clientX, ev.clientY);
        if (slot !== over) {
            if (over) over.classList.remove("drop-over");
            if (slot) slot.classList.add("drop-over");
            over = slot;
        }
    };
    const end = (ev) => {
        if (ev.pointerId !== e.pointerId) return;
        window.removeEventListener("pointermove", move);
        window.removeEventListener("pointerup", end);
        window.removeEventListener("pointercancel", end);
        clearInterval(scrollTimer);
        if (!ghost) return; // a tap, not a drag
        ghost.remove();
        box.classList.remove("drag-source");
        document.querySelectorAll(".wall-slot").forEach((s) => s.classList.remove("drop-ready", "drop-over"));
        dragging = false;
        if (ev.type === "pointerup" && slotAt(ev.clientX, ev.clientY)) promote(tag, device);
    };
    window.addEventListener("pointermove", move, { passive: false });
    window.addEventListener("pointerup", end);
    window.addEventListener("pointercancel", end);
}

// ---- Wall surface (promotions) -------------------------------------------

// Remote devices sending a value tagged with `metric`.
function candidatesFor(remote, metric) {
    const out = [];
    for (const dev of (remote && remote.devices) || []) {
        if ((dev.sensors || []).some((s) => s.tag === metric)) out.push(dev.device);
    }
    return out;
}

function renderWall(current, promotions) {
    const slots = document.getElementById("wall-slots");
    slots.innerHTML = "";
    for (const metric of Object.keys(PROMOTABLE)) {
        const meta = METRIC_META[metric];
        const p = (promotions || []).find((x) => x.metric === metric) || {};
        const col = el("div", "col-12 col-md-6");
        col.innerHTML = `
            <div class="wall-slot" data-metric="${metric}">
                <div class="d-flex align-items-center mb-2">
                    <span class="icon"><i class="bi ${meta.icon}"></i></span>
                    <span class="ms-2 fw-semibold slot-label"></span>
                </div>
                <div class="slot-body"></div>
            </div>`;
        col.querySelector(".slot-label").textContent = meta.label;
        const slot = col.querySelector(".wall-slot");
        const body = col.querySelector(".slot-body");

        if (p.device) {
            slot.classList.add("filled");
            body.innerHTML = `
                <div class="d-flex align-items-center">
                    <span class="value"></span>${statusBadge(p.status)}
                </div>
                <div class="d-flex align-items-center mt-1">
                    <span class="remote-badge"><i class="bi bi-broadcast-pin"></i><span></span></span>
                    <button type="button" class="btn btn-link btn-sm ms-auto demote-btn">
                        <i class="bi bi-x-circle"></i> Rimuovi
                    </button>
                </div>`;
            body.querySelector(".value").textContent = fmt(p.value, meta.unit);
            body.querySelector(".remote-badge span").textContent = p.device;
            body.querySelector(".demote-btn").addEventListener("click", () => demote(metric));
        } else {
            const candidates = candidatesFor(lastRemote, metric);
            const optional = metric === "surfaceHumidity" ? " Opzionale: senza, l'umidità viene calcolata." : "";
            body.innerHTML = `<div class="slot-placeholder"><i class="bi bi-box-arrow-in-down"></i><span></span></div>`;
            body.querySelector(".slot-placeholder span").textContent = candidates.length
                ? `Trascina qui ${candidates.join(", ")}.${optional}`
                : `Nessun sensore remoto invia il tag "${metric}".${optional}`;
        }
        slots.appendChild(col);
    }

    const basis = document.getElementById("wall-basis");
    basis.textContent = current ? (MOLD_BASIS_TEXT[current.moldRiskBasis] || "") : "";
}

async function promote(metric, device) {
    const res = await api("remote/promotions", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ metric, device }),
    });
    if (!res) alert("Promozione non riuscita: controlla che il sensore sia online e invii il tag corretto.");
    await fetchAll();
}

async function demote(metric) {
    const res = await api("remote/promotions?metric=" + encodeURIComponent(metric), { method: "DELETE" });
    if (!res) alert("Operazione non riuscita.");
    await fetchAll();
}

function renderInsights(current) {
    const alert = document.getElementById("insights-alert");
    if (!current) {
        alert.className = "alert alert-secondary";
        alert.innerHTML = '<i class="bi bi-wifi-off"></i> Dispositivo non raggiungibile.';
        return;
    }
    const levelMap = { info: "info", warning: "warn", error: "bad" };
    const items = (current.warnings || []).map((w) => ({
        text: w.message,
        level: levelMap[w.severity] || "info",
    }));
    if (items.length === 0) {
        items.push({ text: "Tutte le condizioni ambientali sono nella norma.", level: "good" });
    }

    alert.className = "alert";
    alert.innerHTML = "";
    for (const it of items) {
        const div = el("div", "insight-item insight-" + it.level);
        const icon = it.level === "good" ? "bi-check-circle" : it.level === "bad" ? "bi-exclamation-octagon"
            : it.level === "warn" ? "bi-exclamation-triangle" : "bi-info-circle";
        div.innerHTML = `<i class="bi ${icon}"></i> `;
        div.appendChild(document.createTextNode(it.text));
        alert.appendChild(div);
    }
}

function formatUptime(seconds) {
    if (!seconds) return "—";
    const d = Math.floor(seconds / 86400);
    const h = Math.floor((seconds % 86400) / 3600);
    const min = Math.floor((seconds % 3600) / 60);
    const parts = [];
    if (d) parts.push(d + "g");
    if (h) parts.push(h + "h");
    if (min) parts.push(min + "m");
    return parts.length ? parts.join(" ") : seconds + "s";
}

function formatBytes(b) {
    if (!isNum(b)) return "—";
    return b >= 1024 ? (b / 1024).toFixed(1) + " KB" : b + " B";
}

function renderDiagnostics(status) {
    const grid = document.getElementById("diagnostics-grid");
    grid.innerHTML = "";
    if (!status) return;

    const wifi = status.wifiConnected
        ? status.signalStrengthDbm + " dBm"
        : status.apMode ? "access point" : "disconnesso";
    const rows = [
        ["IP", status.ip || "—"],
        ["Hostname", status.hostname ? status.hostname + ".local" : "—"],
        ["Wi-Fi", wifi],
        ["Uptime", formatUptime(status.uptimeSeconds)],
        ["Heap libero", formatBytes(status.freeHeap)],
        ["Flash libero", formatBytes(status.freeStorage)],
        ["NTP", status.ntpSynced ? "sincronizzato" : "non sincronizzato"],
        ["Sensori locali", status.sensorCount],
        ["Dispositivi remoti", status.remoteDeviceCount],
        ["Campioni storico", status.historySamples],
        ["Firmware", status.firmwareVersion || "—"],
    ];

    for (const [label, val] of rows) {
        const item = el("div", "col-6 col-md-4 col-lg-2");
        item.innerHTML = `<div class="diagnostics-item"><div class="label">${label}</div><div class="val"></div></div>`;
        item.querySelector(".val").textContent = val === undefined || val === null ? "—" : String(val);
        grid.appendChild(item);
    }
}

function renderHeader(current, status) {
    const badge = document.getElementById("connection-status");
    const connected = !!current || !!status;
    badge.style.backgroundColor = connected ? "#198754" : "#dc3545";
    badge.innerHTML = connected
        ? '<i class="bi bi-wifi"></i> <span class="d-none d-sm-inline">connesso</span>'
        : '<i class="bi bi-wifi-off"></i> <span class="d-none d-sm-inline">disconnesso</span>';

    const simulated = (current && current.simulated) || (status && status.simulated);
    document.getElementById("simulated-badge").classList.toggle("d-none", !simulated);

    if (connected) {
        document.getElementById("last-update").textContent =
            "Aggiornato " + new Date().toLocaleTimeString("it-IT");
    }
}

// ---- Charts --------------------------------------------------------------

function getCss(varName) {
    return getComputedStyle(document.documentElement).getPropertyValue(varName).trim();
}

function setupChart() {
    if (typeof Chart === "undefined") {
        console.warn("Chart.js non disponibile: modalità testuale");
        document.querySelector(".chart-box").classList.add("d-none");
        const fb = document.getElementById("chart-fallback");
        fb.classList.remove("d-none");
        fb.textContent = "Grafico non disponibile (Chart.js non caricato: serve accesso a Internet).";
        return false;
    }
    const ctx = document.getElementById("history-chart");
    chart = new Chart(ctx, {
        type: "line",
        data: { labels: [], datasets: [{ label: "", data: [], fill: true, tension: 0.3, pointRadius: 0 }] },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            animation: false,
            interaction: { mode: "index", intersect: false },
            plugins: { legend: { labels: {} } },
            scales: { x: { ticks: { maxTicksLimit: 8 } }, y: {} },
        },
    });
    applyChartTheme();
    return true;
}

function applyChartTheme() {
    if (!chart) return;
    const text = getCss("--chart-text");
    const grid = getCss("--chart-grid");
    const accent = getCss("--accent");
    chart.options.plugins.legend.labels.color = text;
    for (const axis of ["x", "y"]) {
        chart.options.scales[axis].ticks = Object.assign(chart.options.scales[axis].ticks || {}, { color: text });
        chart.options.scales[axis].grid = { color: grid };
    }
    const ds = chart.data.datasets[0];
    ds.borderColor = accent;
    ds.backgroundColor = accent + "22";
    chart.update();
}

function sampleTimeLabel(ts) {
    // Before NTP sync the device uses uptime seconds instead of Unix time.
    if (ts < 1700000000) return "+" + formatUptime(ts);
    return new Date(ts * 1000).toLocaleString("it-IT", {
        hour: "2-digit", minute: "2-digit", day: currentRange > 12 ? "2-digit" : undefined,
    });
}

function renderChart(history, metric) {
    const samples = (history && history.samples) || [];
    const meta = METRIC_META[metric];
    const labels = [];
    const data = [];
    for (const s of samples) {
        if (!isNum(s[metric])) continue;
        labels.push(sampleTimeLabel(s.timestamp));
        data.push(s[metric]);
    }

    if (!chart) {
        const fb = document.getElementById("chart-fallback");
        if (data.length) {
            fb.textContent = `${meta.label}: ultimo valore ${fmt(data[data.length - 1], meta.unit)} (${data.length} campioni)`;
        }
        return;
    }
    chart.data.labels = labels;
    chart.data.datasets[0].data = data;
    chart.data.datasets[0].label = meta.label + (meta.unit ? " (" + meta.unit + ")" : "");
    chart.update();
}

function renderChartStats(history, metric) {
    const container = document.getElementById("chart-stats");
    container.innerHTML = "";
    const samples = (history && history.samples) || [];
    const values = samples.map((s) => s[metric]).filter(isNum);
    const unit = METRIC_META[metric].unit;

    if (values.length === 0) {
        container.innerHTML =
            '<div class="text-muted small">Nessun dato ancora: il primo campione viene salvato dopo 5 minuti.</div>';
        return;
    }
    const min = Math.min(...values);
    const max = Math.max(...values);
    const mean = values.reduce((a, b) => a + b, 0) / values.length;
    const rows = [
        ["Minimo", fmt(min, unit)],
        ["Massimo", fmt(max, unit)],
        ["Media", fmt(mean, unit)],
        ["Campioni", String(values.length)],
    ];
    for (const [label, val] of rows) {
        const row = el("div", "stat-row");
        row.innerHTML = `<span>${label}</span><span>${val}</span>`;
        container.appendChild(row);
    }
}

function renderHistory() {
    renderChart(lastHistory, currentMetric);
    renderChartStats(lastHistory, currentMetric);
}

// ---- Data fetch ----------------------------------------------------------

async function fetchHistory() {
    const history = await api("history?hours=" + currentRange);
    if (history) {
        lastHistory = history;
        lastHistoryFetch = Date.now();
    }
    renderHistory();
}

async function fetchAll() {
    const [current, status, remote, promos] = await Promise.all(
        [api("current"), api("status"), api("remote"), api("remote/promotions")]);
    const promotions = promos ? promos.promotions : null;
    if (remote) lastRemote = remote;
    renderHeader(current, status);
    if (!dragging) {
        renderCards(current, remote, promotions);
        renderWall(current, promotions);
    }
    renderInsights(current);
    renderDiagnostics(status);

    if (Date.now() - lastHistoryFetch >= HISTORY_REFRESH_MS) {
        await fetchHistory();
    }
}

// ---- UI wiring -----------------------------------------------------------

function populateMetricSelect() {
    const select = document.getElementById("metric-select");
    select.innerHTML = "";
    for (const key of HISTORY_METRICS) {
        const opt = document.createElement("option");
        opt.value = key;
        opt.textContent = METRIC_META[key].label;
        if (key === currentMetric) opt.selected = true;
        select.appendChild(opt);
    }
    select.addEventListener("change", () => {
        currentMetric = select.value;
        renderHistory();
    });
}

function setupRangeButtons() {
    document.querySelectorAll("[data-range]").forEach((btn) => {
        btn.addEventListener("click", () => {
            document.querySelectorAll("[data-range]").forEach((b) => b.classList.remove("active"));
            btn.classList.add("active");
            currentRange = parseInt(btn.dataset.range, 10);
            fetchHistory();
        });
    });
}

function setupThemeToggle() {
    const btn = document.getElementById("theme-toggle");
    const icon = btn.querySelector("i");
    const apply = (theme) => {
        document.documentElement.setAttribute("data-theme", theme);
        document.documentElement.setAttribute("data-bs-theme", theme);
        icon.className = theme === "dark" ? "bi bi-sun-fill" : "bi bi-moon-stars";
        try { localStorage.setItem("airmonitor-theme", theme); } catch (e) { /* ignore */ }
        applyChartTheme();
    };
    let saved = null;
    try { saved = localStorage.getItem("airmonitor-theme"); } catch (e) { /* ignore */ }
    apply(saved || document.documentElement.getAttribute("data-theme") || "dark");
    btn.addEventListener("click", () => {
        const current = document.documentElement.getAttribute("data-theme");
        apply(current === "dark" ? "light" : "dark");
    });
}

// ---- Boot ----------------------------------------------------------------

async function boot() {
    setupChart();
    setupThemeToggle();
    populateMetricSelect();
    setupRangeButtons();

    await fetchAll();
    setInterval(fetchAll, REFRESH_MS);
}

if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", boot);
} else {
    boot();
}
