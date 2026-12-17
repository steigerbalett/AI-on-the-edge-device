"use strict";

// Page "Rejected Readings": rounds saved by [Debug] SaveRejectedReadings in /log/diagnostics/<yyyymmdd-hhmmss>/
// (idea from the fork of philipthamm, own implementation)
(function () {
    const root = getDomainname() + "/fileserver/log/diagnostics/";
    const captureId = /^\d{8}-\d{6}$/;
    const $ = id => document.getElementById(id);
    let active = null;
    let revision = 0;

    async function fetchFile(url) {
        const response = await fetch(url, { cache: "no-store" });
        if (!response.ok) {
            throw new Error("HTTP " + response.status);
        }
        return response;
    }

    function add(tag, text, parent, cls) {
        const el = document.createElement(tag);
        if (text) {
            el.textContent = text;
        }
        if (cls) {
            el.className = cls;
        }
        parent.append(el);
        return el;
    }

    function formatTime(id) {
        return id.replace(/^(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d)(\d\d)$/, "$1-$2-$3 $4:$5:$6");
    }

    function readingCard(title, readings, field, extra) {
        const card = add("div", "", $("readings"), "rr-card");
        add("h3", title, card);
        const entries = Object.entries(readings || {});
        if (!entries.length) {
            add("p", "not available yet", card, "rr-muted");
        }
        for (const [name, r] of entries) {
            add("p", name + ": " + (r[field] || "-"), card);
            if (field === "raw" && r.error && r.error !== "no error") {
                add("p", r.error, card, "rr-error");
            }
        }
        if (extra) {
            add("p", extra, card, "rr-muted");
        }
    }

    function showReadings(record, next) {
        $("readings").replaceChildren();
        readingCard("Rejected round (raw value)", record.readings, "raw", formatTime(record.round));
        readingCard("Previous accepted value", record.previous || record.readings, record.previous ? "value" : "pre");
        readingCard("Next accepted value", next ? next.readings : null, "value", next ? formatTime(next.round) : "");
    }

    function showFrames(base) {
        $("frames").replaceChildren();
        const card = add("div", "", $("frames"), "rr-card rr-frame");
        add("h3", "Aligned image", card);
        const img = add("img", "", card);
        img.alt = "aligned image";
        img.onerror = () => { img.remove(); add("p", "image not available", card, "rr-muted"); };
        img.src = base + "aligned.jpg";
    }

    function storageKey(id, region) {
        return "aiOnTheEdgeLabel/" + id + "/" + region.image;
    }

    function updateExport() {
        $("export").disabled = !active || !active.entries.some(e => e.input.value !== "" && e.input.validity.valid);
    }

    function showRegions(id, base, regions) {
        $("regions").replaceChildren();
        const entries = [];
        for (const region of regions || []) {
            const card = add("div", "", $("regions"), "rr-card rr-roi");
            add("h3", region.group + "." + region.name + " (" + region.kind + ")", card);
            const prediction = (region.prediction == null || region.prediction < 0 || region.model_rejected) ?
                "not readable" : Number(region.prediction).toFixed(region.kind === "digit" ? 0 : 1);
            add("p", "Prediction: " + prediction, card);
            if (!region.used_for_value) {
                add("p", "not used for the value", card, "rr-muted");
            }
            const img = add("img", "", card);
            img.alt = region.name;
            img.src = base + region.image;
            const label = add("label", "Correct value ", card);
            const input = add("input", "", label);
            input.type = "number";
            input.min = "0";
            input.max = region.kind === "digit" ? "9" : "9.99";
            input.step = region.kind === "digit" ? "1" : "0.1";
            try {
                input.value = localStorage.getItem(storageKey(id, region)) || "";
            } catch (e) { /* storage not available */ }
            input.addEventListener("input", () => {
                try {
                    if (input.value !== "" && input.validity.valid) {
                        localStorage.setItem(storageKey(id, region), input.value);
                    } else {
                        localStorage.removeItem(storageKey(id, region));
                    }
                } catch (e) { /* storage not available */ }
                updateExport();
            });
            entries.push({ region, input });
        }
        return entries;
    }

    async function openCapture() {
        const id = $("captures").value;
        if (!captureId.test(id)) {
            return;
        }
        const version = ++revision;
        const base = root + id + "/";
        $("review").hidden = true;
        $("status").textContent = "Loading ...";
        try {
            const record = await (await fetchFile(base + "reading.json")).json();
            const next = await fetchFile(base + "next.json").then(r => r.json()).catch(() => null);
            if (version !== revision) {
                return;
            }
            showReadings(record, next);
            showFrames(base);
            $("alignment").querySelector("pre").textContent = JSON.stringify(record.alignment || {}, null, 2);
            active = { id, base, record, next, entries: [] };
            active.entries = showRegions(id, base, record.regions);
            updateExport();
            $("status").textContent = "";
            $("export-status").textContent = "";
            $("review").hidden = false;
        } catch (e) {
            if (version === revision) {
                $("status").textContent = "This round could not be loaded. Refresh the list and try again.";
            }
        }
    }

    async function refreshList() {
        ++revision;
        const select = $("captures");
        const selected = select.value;
        $("reload").disabled = true;
        select.disabled = true;
        $("review").hidden = true;
        $("status").textContent = "Loading the list ...";
        select.replaceChildren();
        try {
            const html = await (await fetchFile(root)).text();
            const doc = new DOMParser().parseFromString(html, "text/html");
            const ids = new Set();
            for (const link of doc.querySelectorAll("a[href]")) {
                const parts = link.getAttribute("href").split("/").filter(p => p);
                const id = parts.length ? parts[parts.length - 1] : "";
                if (captureId.test(id)) {
                    ids.add(id);
                }
            }
            for (const id of [...ids].sort().reverse()) {
                add("option", formatTime(id), select).value = id;
            }
            if (!ids.size) {
                $("status").textContent = "No rejected readings saved yet. Is Save Rejected Readings switched on (Configuration, Debug)?";
                return;
            }
            if (ids.has(selected)) {
                select.value = selected;
            }
            select.disabled = false;
            await openCapture();
        } catch (e) {
            $("status").textContent = "No rejected readings saved yet. Is Save Rejected Readings switched on (Configuration, Debug)?";
        } finally {
            $("reload").disabled = false;
        }
    }

    async function exportTraining() {
        const capture = active;
        const entries = capture.entries.filter(e => e.input.value !== "" && e.input.validity.valid);
        if (!entries.length) {
            return;
        }
        $("export").disabled = true;
        $("export-status").textContent = "Preparing the download ...";
        try {
            const zip = new JSZip();
            const labels = [];
            for (const { region, input } of entries) {
                zip.file("images/" + region.image, await (await fetchFile(capture.base + region.image)).blob());
                if (region.input) {
                    const modelInput = await fetchFile(capture.base + region.input).then(r => r.blob()).catch(() => null);
                    if (modelInput) {
                        zip.file("inputs/" + region.input, modelInput);
                    }
                }
                labels.push(Object.assign({}, region, { label: Number(input.value) }));
            }
            zip.file("labels.json", JSON.stringify({ round: capture.id, labels }, null, 2));
            zip.file("reading.json", JSON.stringify(capture.record, null, 2));
            if (capture.next) {
                zip.file("next.json", JSON.stringify(capture.next, null, 2));
            }
            const url = URL.createObjectURL(await zip.generateAsync({ type: "blob" }));
            const link = document.createElement("a");
            link.href = url;
            link.download = "training-" + capture.id + ".zip";
            document.body.append(link);
            link.click();
            link.remove();
            setTimeout(() => URL.revokeObjectURL(url), 30000);
            $("export-status").textContent = "Training ZIP downloaded.";
        } catch (e) {
            $("export-status").textContent = "Download failed, please try again.";
        } finally {
            updateExport();
        }
    }

    $("captures").addEventListener("change", openCapture);
    $("reload").addEventListener("click", refreshList);
    $("export").addEventListener("click", exportTraining);
    refreshList();
})();
