/*
 * Dark mode for the web UI.
 *
 * The pages use many inline colors, so instead of a second color scheme the page body is
 * inverted (filter: invert + hue-rotate keeps the hues) and pictures, camera images, video and
 * canvases are inverted back, so they keep their real colors.
 *
 * Pages are shown inside the iframe of index.html (and setup.html). Only the topmost page
 * inverts its body, which also inverts the frames inside it. Every page below it only inverts
 * its own pictures back. The choice ("auto", "dark", "light") is stored in localStorage,
 * "auto" follows the dark mode setting of the operating system / browser.
 *
 * Include it as early as possible in <head>, it sets the theme before the page is drawn.
 */
(function () {
    "use strict";

    var KEY = "aiOnTheEdgeTheme";
    var MODES = ["auto", "dark", "light"];
    // pictures and elements marked with data-darkmode-keep keep their real colors
    var MEDIA = "img, video, canvas, picture, object, embed, [data-darkmode-keep]";
    var INVERT = "filter: invert(1) hue-rotate(180deg);";

    function topWindow() {
        try {
            if (window.top && window.top.document) {
                return window.top;  // same origin: the topmost page decides
            }
        } catch (e) { /* other origin */ }
        return window;
    }

    function storedMode() {
        try {
            var mode = window.localStorage.getItem(KEY);
            if (MODES.indexOf(mode) >= 0) {
                return mode;
            }
        } catch (e) { /* storage disabled */ }
        return "auto";
    }

    function isDark(mode) {
        if (mode === "auto") {
            return !!(window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches);
        }
        return mode === "dark";
    }

    function addStyle(doc) {
        if (doc.getElementById("darkmode-style")) {
            return;
        }
        var css =
            /* topmost page: dark canvas, inverted body */
            "html[data-theme='dark'] { background-color: #000; }\n" +
            "html[data-theme='dark'] body { " + INVERT + " }\n" +
            /* pictures in an inverted page get their real colors back */
            MEDIA.split(", ").map(function (m) { return "html[data-theme='dark'] body " + m; }).join(", ") + " { " + INVERT + " }\n" +
            /* no double inversion of pictures inside a kept element */
            "html[data-theme='dark'] [data-darkmode-keep] img, html[data-theme='dark'] [data-darkmode-keep] canvas { filter: none; }\n" +
            MEDIA.split(", ").map(function (m) { return "html[data-dark-media] " + m; }).join(", ") + " { " + INVERT + " }\n";
        var style = doc.createElement("style");
        style.id = "darkmode-style";
        style.appendChild(doc.createTextNode(css));
        (doc.head || doc.documentElement).appendChild(style);
    }

    // Sets the theme of one window and of all same origin frames inside it
    function applyTo(win, dark, isTop) {
        var doc;
        try {
            doc = win.document;
        } catch (e) {
            return;  // frame of another origin
        }
        if (!doc || !doc.documentElement) {
            return;
        }
        addStyle(doc);
        var root = doc.documentElement;
        if (isTop && dark) {
            root.setAttribute("data-theme", "dark");
        } else {
            root.removeAttribute("data-theme");
        }
        if (!isTop && dark) {
            root.setAttribute("data-dark-media", "");
        } else {
            root.removeAttribute("data-dark-media");
        }
        for (var i = 0; i < win.frames.length; i++) {
            applyTo(win.frames[i], dark, false);
        }
    }

    function refresh() {
        var top = topWindow();
        var dark = isDark(storedMode());
        if (top === window) {
            applyTo(window, dark, true);
        } else {
            // a frame only follows the topmost page
            var topDark = false;
            try {
                topDark = top.document.documentElement.getAttribute("data-theme") === "dark";
            } catch (e) { /* other origin */ }
            applyTo(window, topDark, false);
        }
        updateLabels(top, storedMode());
    }

    var ICONS = { auto: "\u25D0", dark: "\u263E", light: "\u2600" };   // half circle, moon, sun
    var TITLES = { auto: "Theme: Auto (follows the system)", dark: "Theme: Dark", light: "Theme: Light" };

    function updateLabels(win, mode) {
        var text = { auto: "Theme: Auto", dark: "Theme: Dark", light: "Theme: Light" }[mode];
        try {
            var els = win.document.querySelectorAll("[data-darkmode-label]");
            for (var i = 0; i < els.length; i++) {
                els[i].textContent = text;
            }
            var button = win.document.getElementById("darkmode-toggle");
            if (button) {
                button.textContent = ICONS[mode];
                button.title = TITLES[mode] + " - click to switch";
            }
        } catch (e) { /* other origin */ }
    }

    /* Visible switch in the top right corner of the topmost page (index.html shows every page in its
     * frame, so it is visible on all pages). Pages can opt out with <html data-darkmode-nobutton>. */
    function addToggle() {
        if (topWindow() !== window || !document.body || document.getElementById("darkmode-toggle") ||
            document.documentElement.hasAttribute("data-darkmode-nobutton")) {
            return;
        }
        var button = document.createElement("button");
        button.id = "darkmode-toggle";
        button.type = "button";
        button.setAttribute("data-darkmode-keep", "");
        button.setAttribute("aria-label", "Switch theme");
        button.style.cssText = "position:fixed; top:6px; right:8px; z-index:10000; width:30px; height:30px; padding:0;" +
            "border:1px solid #888; border-radius:50%; background:#444; color:#fff; font-size:17px; line-height:28px;" +
            "cursor:pointer; opacity:0.85; font-family:Arial, sans-serif;";
        button.onclick = function () { cycle(); };
        document.body.appendChild(button);
        updateLabels(window, storedMode());
    }

    // Auto -> Dark -> Light -> Auto
    function cycle() {
        var next = MODES[(MODES.indexOf(storedMode()) + 1) % MODES.length];
        try {
            window.localStorage.setItem(KEY, next);
        } catch (e) { /* storage disabled */ }
        var top = topWindow();
        applyTo(top, isDark(next), true);
        updateLabels(top, next);
        return false;
    }

    window.darkMode = { cycle: cycle, refresh: refresh };

    /* Common look (ui.css): loaded here because every page, also the ones generated by the firmware, includes this
     * script early in <head>. Large screens scale pages up (html.ui-zoom), except pages with a drawing canvas (their
     * mouse coordinates would no longer fit) and the frame page index.html (data-ui-shell, it would scale the frame). */
    (function loadUi() {
        var root = document.documentElement;
        root.classList.add("ui");
        if (document.getElementById("ui-style")) {
            return;
        }
        var version = "";
        try {
            var src = (document.currentScript && document.currentScript.src) || "";
            var q = src.indexOf("?");
            version = q >= 0 ? src.substring(q) : "";
        } catch (e) { /* old browser */ }
        var link = document.createElement("link");
        link.id = "ui-style";
        link.rel = "stylesheet";
        link.href = "/ui.css" + version;
        (document.head || root).appendChild(link);
        document.addEventListener("DOMContentLoaded", function () {
            if (!root.hasAttribute("data-ui-shell") && !document.querySelector("canvas")) {
                root.classList.add("ui-zoom");
            }
        });
    })();

    refresh();
    document.addEventListener("DOMContentLoaded", function () {
        refresh();
        addToggle();
    });

    if (window.matchMedia) {
        var query = window.matchMedia("(prefers-color-scheme: dark)");
        var onChange = function () {
            if (topWindow() === window && storedMode() === "auto") {
                refresh();
            }
        };
        if (query.addEventListener) {
            query.addEventListener("change", onChange);
        } else if (query.addListener) {
            query.addListener(onChange);
        }
    }

    // another tab changed the theme
    window.addEventListener("storage", function (event) {
        if (event.key === KEY && topWindow() === window) {
            applyTo(window, isDark(storedMode()), true);
            updateLabels(window, storedMode());
        }
    });
})();
