import QtQuick 2.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0

// The manual text. Settings shows this in the page beside the list.
Item {
    id: manualView

    property string rawMarkdownText: ""

    Component.onCompleted: {
        loadInstructions();
    }

    // Reload when language changes
    Connections {
        target: Context
        function onLanguageChanged() {
            loadInstructions();
        }
    }

    property var sections: []

    function loadInstructions() {
        var content = Context.readLocalFile("qrc:/INSTRUCTIONS.md");
        rawMarkdownText = content || "";
        if (content)
            sections = manualSections(content);
        else
            sections = [{ slug: "", html: "<p style='color: #ff4d4d;'>" + qsTr("The manual could not be loaded.") + "</p>" }];
    }

    // A "##" line starts a section. "###" stays inside that section.
    function isSectionHeading(line) {
        return line.indexOf("## ") === 0 && line.charAt(2) === " ";
    }

    function manualSections(md) {
        var lines = md.replace(/\r\n/g, "\n").split("\n");
        var out = [];
        var slug = "";
        var buf = [];
        var push = function() {
            if (buf.length === 0)
                return;
            out.push({ slug: slug, html: markdownToHtml(buf.join("\n")) });
        };
        for (var i = 0; i < lines.length; ++i) {
            if (isSectionHeading(lines[i])) {
                push();
                slug = ScrollInput.manualAnchor(lines[i].substring(3));
                buf = [lines[i]];
            } else {
                buf.push(lines[i]);
            }
        }
        push();
        return out;
    }

    function followLink(link) {
        if (link.indexOf("http://") === 0 || link.indexOf("https://") === 0) {
            WebBrowser.open(link);
            return;
        }
        var anchor = link;
        if (anchor.indexOf("#") === 0)
            anchor = anchor.substring(1);
        anchor = decodeURIComponent(anchor);
        for (var i = 0; i < sectionRepeater.count; ++i) {
            var item = sectionRepeater.itemAt(i);
            if (!item || item.sectionSlug !== anchor)
                continue;
            var limit = Math.max(0, scroll.contentHeight - scroll.height);
            scroll.contentY = Math.max(0, Math.min(item.y, limit));
            scroll.cancelFlick();
            return;
        }
    }

    function markdownToHtml(md) {
        if (!md) return "";
        
        function getIconHtml(name) {
            var n = name.trim().toLowerCase();
            var svgs = {
                "quit": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff3333' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='6' x2='6' y2='18'></line><line x1='6' y1='6' x2='18' y2='18'></line></svg>",
                "close": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff3333' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='6' x2='6' y2='18'></line><line x1='6' y1='6' x2='18' y2='18'></line></svg>",
                "pin": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><line x1='12' x2='12' y1='17' y2='22'></line><path d='M5 17h14v-1.76a2 2 0 0 0-.44-1.24l-2.78-3.56A2 2 0 0 1 15 9.2V5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v4.2a2 2 0 0 1-.78 1.24L5.44 14a2 2 0 0 0-.44 1.24Z'></path></svg>",
                "fullscreen": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='m21 21-6-6m6 6V15m0 6h-6M3 3l6 6M3 3v6M3 3h6M3 21l6-6M3 21v-6M3 21h6M21 3l-6 6M21 3v6M21 3h-6'></path></svg>",
                "minimize": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#38bdf8' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='5' y1='19' x2='19' y2='19'></line><line x1='12' y1='5' x2='12' y2='14'></line><polyline points='7 10 12 15 17 10'></polyline></svg>",
                "options": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='#ff7a00' fill-rule='evenodd' d='M13.47 23.49C13.84 23.39 13.84 23.38 14.03 21.57C14.14 20.49 14.10 20.56 14.78 20.35C14.97 20.29 15.42 20.10 15.78 19.92C16.14 19.74 16.47 19.60 16.52 19.60C16.56 19.60 16.95 19.88 17.38 20.23C18.15 20.85 18.65 21.21 18.80 21.26C18.90 21.29 19.13 21.18 19.35 20.99C20.23 20.23 21.19 19.22 21.27 18.96C21.31 18.84 21.17 18.45 21.09 18.45C21.07 18.45 21.05 18.42 21.05 18.38C21.05 18.34 21.02 18.30 20.98 18.28C20.93 18.27 20.90 18.22 20.90 18.19C20.90 18.15 20.86 18.10 20.80 18.06C20.74 18.03 20.70 17.97 20.70 17.94C20.70 17.91 20.67 17.86 20.63 17.83C20.56 17.77 19.79 16.81 19.67 16.63C19.61 16.53 19.63 16.46 19.94 15.77C20.13 15.36 20.35 14.84 20.42 14.61C20.54 14.25 20.61 14.14 20.70 14.12C20.71 14.12 20.89 14.10 21.10 14.08C21.31 14.06 21.57 14.02 21.68 14.00C21.79 13.97 22.12 13.93 22.43 13.90C23.29 13.81 23.39 13.78 23.45 13.54C23.64 12.83 23.64 11.00 23.45 10.42C23.39 10.23 23.23 10.18 22.52 10.10C21.97 10.03 21.83 10.01 21.43 9.95C21.26 9.92 21.03 9.90 20.92 9.90C20.64 9.90 20.60 9.85 20.35 9.17C20.23 8.84 20.01 8.32 19.86 8.02L19.58 7.46L19.73 7.27C19.87 7.08 20.28 6.58 20.56 6.26C20.64 6.17 20.70 6.07 20.70 6.04C20.70 6.02 20.73 5.98 20.77 5.97C20.82 5.95 20.85 5.91 20.85 5.87C20.85 5.83 20.90 5.77 20.95 5.74C21.01 5.70 21.05 5.65 21.05 5.61C21.05 5.58 21.07 5.55 21.09 5.55C21.16 5.55 21.31 5.16 21.28 5.04C21.26 4.93 20.67 4.24 20.12 3.67C19.68 3.21 19.01 2.70 18.85 2.70C18.76 2.70 18.25 3.07 17.40 3.75C16.65 4.35 16.40 4.50 16.34 4.36C16.30 4.26 15.15 3.75 14.46 3.53C14.13 3.42 14.13 3.42 14.00 2.31C13.83 0.87 13.79 0.70 13.65 0.59C13.34 0.36 10.95 0.34 10.39 0.56C10.20 0.63 10.18 0.74 10.00 2.15C9.92 2.82 9.83 3.39 9.81 3.41C9.79 3.43 9.51 3.54 9.20 3.65C8.55 3.88 8.08 4.09 7.74 4.31L7.50 4.46L7.31 4.33C7.20 4.26 6.69 3.86 6.18 3.45C5.59 2.98 5.20 2.70 5.13 2.70C4.87 2.70 3.53 3.93 2.92 4.73C2.65 5.09 2.65 5.09 2.71 5.26C2.75 5.35 2.82 5.46 2.87 5.49C2.91 5.53 2.95 5.59 2.95 5.63C2.95 5.66 2.98 5.70 3.02 5.72C3.07 5.73 3.10 5.78 3.10 5.82C3.10 5.86 3.13 5.90 3.17 5.92C3.22 5.93 3.25 5.98 3.25 6.02C3.25 6.06 3.27 6.10 3.29 6.11C3.33 6.12 3.59 6.44 4.19 7.18L4.41 7.45L4.08 8.12C3.90 8.48 3.68 9.01 3.59 9.29C3.42 9.83 3.35 9.90 3.05 9.90C2.96 9.90 2.60 9.94 2.24 10.00C1.87 10.05 1.38 10.12 1.15 10.15C0.67 10.21 0.64 10.23 0.56 10.38C0.36 10.76 0.35 12.98 0.55 13.57C0.61 13.76 0.75 13.81 1.73 13.93C2.08 13.98 2.58 14.04 2.84 14.07C3.39 14.14 3.40 14.15 3.57 14.68C3.65 14.89 3.86 15.40 4.05 15.80C4.37 16.45 4.39 16.53 4.33 16.62C4.26 16.73 3.56 17.58 3.30 17.90C3.22 17.99 3.15 18.09 3.15 18.11C3.15 18.13 3.12 18.17 3.07 18.18C3.03 18.20 3.00 18.24 3.00 18.27C3.00 18.31 2.96 18.37 2.92 18.41C2.80 18.50 2.65 18.85 2.69 18.95C2.83 19.36 4.83 21.30 5.11 21.30C5.24 21.30 5.48 21.13 6.50 20.31C7.03 19.88 7.42 19.60 7.49 19.60C7.55 19.60 7.70 19.66 7.84 19.74C8.14 19.92 8.93 20.26 9.35 20.40C9.82 20.55 9.82 20.54 9.92 21.27C10.16 23.07 10.20 23.37 10.24 23.41C10.42 23.59 12.89 23.65 13.47 23.49ZM10.81 16.90C9.11 16.44 7.86 15.30 7.22 13.62C7.15 13.43 7.11 13.25 7.12 13.22C7.13 13.18 7.12 13.14 7.10 13.12C7.07 13.11 7.05 13.05 7.05 13.01C7.06 12.96 7.06 12.91 7.05 12.89C7.04 12.87 7.03 12.81 7.03 12.75C7.02 12.70 7.01 12.64 7.00 12.62C7.00 12.61 7.00 12.31 7.00 11.95C7.00 11.59 7.00 11.29 7.00 11.28C7.01 11.26 7.02 11.21 7.03 11.15C7.03 11.10 7.04 11.03 7.05 11.01C7.06 10.99 7.06 10.96 7.06 10.94C7.05 10.92 7.10 10.75 7.16 10.57C7.67 8.89 9.08 7.55 10.80 7.10C11.32 6.96 12.68 6.97 13.26 7.12C14.67 7.50 15.84 8.47 16.51 9.82C16.67 10.14 16.87 10.65 16.88 10.78C16.88 10.80 16.90 10.86 16.92 10.91C16.94 10.96 16.95 11.03 16.93 11.07C16.92 11.11 16.92 11.16 16.94 11.17C16.96 11.19 16.98 11.27 16.98 11.34C16.99 11.41 16.99 11.48 17.00 11.49C17.01 11.50 17.01 12.55 17.00 12.56C16.99 12.57 16.99 12.64 16.98 12.71C16.98 12.78 16.96 12.86 16.94 12.88C16.92 12.89 16.92 12.94 16.93 12.98C16.95 13.02 16.94 13.08 16.91 13.12C16.88 13.15 16.86 13.20 16.88 13.21C16.89 13.22 16.85 13.39 16.78 13.58C16.26 15.12 15.07 16.26 13.43 16.83C12.88 17.02 11.40 17.06 10.81 16.90Z'/></svg>",
                "settings": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='#ff7a00' fill-rule='evenodd' d='M13.47 23.49C13.84 23.39 13.84 23.38 14.03 21.57C14.14 20.49 14.10 20.56 14.78 20.35C14.97 20.29 15.42 20.10 15.78 19.92C16.14 19.74 16.47 19.60 16.52 19.60C16.56 19.60 16.95 19.88 17.38 20.23C18.15 20.85 18.65 21.21 18.80 21.26C18.90 21.29 19.13 21.18 19.35 20.99C20.23 20.23 21.19 19.22 21.27 18.96C21.31 18.84 21.17 18.45 21.09 18.45C21.07 18.45 21.05 18.42 21.05 18.38C21.05 18.34 21.02 18.30 20.98 18.28C20.93 18.27 20.90 18.22 20.90 18.19C20.90 18.15 20.86 18.10 20.80 18.06C20.74 18.03 20.70 17.97 20.70 17.94C20.70 17.91 20.67 17.86 20.63 17.83C20.56 17.77 19.79 16.81 19.67 16.63C19.61 16.53 19.63 16.46 19.94 15.77C20.13 15.36 20.35 14.84 20.42 14.61C20.54 14.25 20.61 14.14 20.70 14.12C20.71 14.12 20.89 14.10 21.10 14.08C21.31 14.06 21.57 14.02 21.68 14.00C21.79 13.97 22.12 13.93 22.43 13.90C23.29 13.81 23.39 13.78 23.45 13.54C23.64 12.83 23.64 11.00 23.45 10.42C23.39 10.23 23.23 10.18 22.52 10.10C21.97 10.03 21.83 10.01 21.43 9.95C21.26 9.92 21.03 9.90 20.92 9.90C20.64 9.90 20.60 9.85 20.35 9.17C20.23 8.84 20.01 8.32 19.86 8.02L19.58 7.46L19.73 7.27C19.87 7.08 20.28 6.58 20.56 6.26C20.64 6.17 20.70 6.07 20.70 6.04C20.70 6.02 20.73 5.98 20.77 5.97C20.82 5.95 20.85 5.91 20.85 5.87C20.85 5.83 20.90 5.77 20.95 5.74C21.01 5.70 21.05 5.65 21.05 5.61C21.05 5.58 21.07 5.55 21.09 5.55C21.16 5.55 21.31 5.16 21.28 5.04C21.26 4.93 20.67 4.24 20.12 3.67C19.68 3.21 19.01 2.70 18.85 2.70C18.76 2.70 18.25 3.07 17.40 3.75C16.65 4.35 16.40 4.50 16.34 4.36C16.30 4.26 15.15 3.75 14.46 3.53C14.13 3.42 14.13 3.42 14.00 2.31C13.83 0.87 13.79 0.70 13.65 0.59C13.34 0.36 10.95 0.34 10.39 0.56C10.20 0.63 10.18 0.74 10.00 2.15C9.92 2.82 9.83 3.39 9.81 3.41C9.79 3.43 9.51 3.54 9.20 3.65C8.55 3.88 8.08 4.09 7.74 4.31L7.50 4.46L7.31 4.33C7.20 4.26 6.69 3.86 6.18 3.45C5.59 2.98 5.20 2.70 5.13 2.70C4.87 2.70 3.53 3.93 2.92 4.73C2.65 5.09 2.65 5.09 2.71 5.26C2.75 5.35 2.82 5.46 2.87 5.49C2.91 5.53 2.95 5.59 2.95 5.63C2.95 5.66 2.98 5.70 3.02 5.72C3.07 5.73 3.10 5.78 3.10 5.82C3.10 5.86 3.13 5.90 3.17 5.92C3.22 5.93 3.25 5.98 3.25 6.02C3.25 6.06 3.27 6.10 3.29 6.11C3.33 6.12 3.59 6.44 4.19 7.18L4.41 7.45L4.08 8.12C3.90 8.48 3.68 9.01 3.59 9.29C3.42 9.83 3.35 9.90 3.05 9.90C2.96 9.90 2.60 9.94 2.24 10.00C1.87 10.05 1.38 10.12 1.15 10.15C0.67 10.21 0.64 10.23 0.56 10.38C0.36 10.76 0.35 12.98 0.55 13.57C0.61 13.76 0.75 13.81 1.73 13.93C2.08 13.98 2.58 14.04 2.84 14.07C3.39 14.14 3.40 14.15 3.57 14.68C3.65 14.89 3.86 15.40 4.05 15.80C4.37 16.45 4.39 16.53 4.33 16.62C4.26 16.73 3.56 17.58 3.30 17.90C3.22 17.99 3.15 18.09 3.15 18.11C3.15 18.13 3.12 18.17 3.07 18.18C3.03 18.20 3.00 18.24 3.00 18.27C3.00 18.31 2.96 18.37 2.92 18.41C2.80 18.50 2.65 18.85 2.69 18.95C2.83 19.36 4.83 21.30 5.11 21.30C5.24 21.30 5.48 21.13 6.50 20.31C7.03 19.88 7.42 19.60 7.49 19.60C7.55 19.60 7.70 19.66 7.84 19.74C8.14 19.92 8.93 20.26 9.35 20.40C9.82 20.55 9.82 20.54 9.92 21.27C10.16 23.07 10.20 23.37 10.24 23.41C10.42 23.59 12.89 23.65 13.47 23.49ZM10.81 16.90C9.11 16.44 7.86 15.30 7.22 13.62C7.15 13.43 7.11 13.25 7.12 13.22C7.13 13.18 7.12 13.14 7.10 13.12C7.07 13.11 7.05 13.05 7.05 13.01C7.06 12.96 7.06 12.91 7.05 12.89C7.04 12.87 7.03 12.81 7.03 12.75C7.02 12.70 7.01 12.64 7.00 12.62C7.00 12.61 7.00 12.31 7.00 11.95C7.00 11.59 7.00 11.29 7.00 11.28C7.01 11.26 7.02 11.21 7.03 11.15C7.03 11.10 7.04 11.03 7.05 11.01C7.06 10.99 7.06 10.96 7.06 10.94C7.05 10.92 7.10 10.75 7.16 10.57C7.67 8.89 9.08 7.55 10.80 7.10C11.32 6.96 12.68 6.97 13.26 7.12C14.67 7.50 15.84 8.47 16.51 9.82C16.67 10.14 16.87 10.65 16.88 10.78C16.88 10.80 16.90 10.86 16.92 10.91C16.94 10.96 16.95 11.03 16.93 11.07C16.92 11.11 16.92 11.16 16.94 11.17C16.96 11.19 16.98 11.27 16.98 11.34C16.99 11.41 16.99 11.48 17.00 11.49C17.01 11.50 17.01 12.55 17.00 12.56C16.99 12.57 16.99 12.64 16.98 12.71C16.98 12.78 16.96 12.86 16.94 12.88C16.92 12.89 16.92 12.94 16.93 12.98C16.95 13.02 16.94 13.08 16.91 13.12C16.88 13.15 16.86 13.20 16.88 13.21C16.89 13.22 16.85 13.39 16.78 13.58C16.26 15.12 15.07 16.26 13.43 16.83C12.88 17.02 11.40 17.06 10.81 16.90Z'/></svg>",
                "sidebar": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='9' y1='3' x2='9' y2='21'></line></svg>",
                "new_window": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='2' y='3' width='14' height='12' rx='2' ry='2'></rect><path d='M8 21h8'></path><path d='M12 17v4'></path><path d='M22 8v10a2 2 0 0 1-2 2H10'></path></svg>",
                "archive": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><ellipse cx='12' cy='5' rx='9' ry='3'></ellipse><path d='M3 5v14c0 1.66 4 3 9 3s9-1.34 9-3V5'></path><path d='M3 12c0 1.66 4 3 9 3s9-1.34 9-3'></path></svg>",
                "manual": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#eab308' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M2 3h6a4 4 0 0 1 4 4v14a3 3 0 0 0-3-3H2z'></path><path d='M22 3h-6a4 4 0 0 0-4 4v14a3 3 0 0 1 3-3h7z'></path></svg>",
                "instructions": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#eab308' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M2 3h6a4 4 0 0 1 4 4v14a3 3 0 0 0-3-3H2z'></path><path d='M22 3h-6a4 4 0 0 0-4 4v14a3 3 0 0 1 3-3h7z'></path></svg>",
                "stats": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#eab308' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='18' y1='20' x2='18' y2='10'></line><line x1='12' y1='20' x2='12' y2='4'></line><line x1='6' y1='20' x2='6' y2='14'></line></svg>",
                "lock": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff7a00' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='11' width='18' height='11' rx='2' ry='2'></rect><path d='M7 11V7a5 5 0 0 1 10 0v4'></path></svg>",
                "unlock": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#8898a6' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='11' width='18' height='11' rx='2' ry='2'></rect><path d='M7 11V7a5 5 0 0 1 9.9-1'></path></svg>",
                "hamburger": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='3' y1='8' x2='21' y2='8'></line><line x1='3' y1='16' x2='21' y2='16'></line><line x1='8' y1='3' x2='8' y2='21'></line><line x1='16' y1='3' x2='16' y2='21'></line></svg>",
                "grid_tools": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='3' y1='8' x2='21' y2='8'></line><line x1='3' y1='16' x2='21' y2='16'></line><line x1='8' y1='3' x2='8' y2='21'></line><line x1='16' y1='3' x2='16' y2='21'></line></svg>",
                "speaker_mute": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff3333' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5'></polygon><line x1='23' y1='9' x2='17' y2='15'></line><line x1='17' y1='9' x2='23' y2='15'></line></svg>",
                "speaker_unmute": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5'></polygon><path d='M19.07 4.93a10 10 0 0 1 0 14.14M15.54 8.46a5 5 0 0 1 0 7.07'></path></svg>",
                "camera": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>",
                "snapshot": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>",
                "play": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><polygon points='5 3 19 12 5 21 5 3'></polygon></svg>",
                "playback": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='#00f5d4' d='M8 5.14v14l11-7z'/></svg>",
                "pause": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='#ffffff' stroke='none'><rect x='6' y='4' width='4' height='16' rx='1'></rect><rect x='14' y='4' width='4' height='16' rx='1'></rect></svg>",
                "time": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline></svg>",
                "clock": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ffffff' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline></svg>",
                "zoom": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='11' y1='8' x2='11' y2='14'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>",
                "zoom_in": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='11' y1='8' x2='11' y2='14'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>",
                "zoom_out": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff3333' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='11' cy='11' r='8'></circle><line x1='21' y1='21' x2='16.65' y2='16.65'></line><line x1='8' y1='11' x2='14' y2='11'></line></svg>",
                "folder": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z'></path></svg>",
                "video_folder": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 7l-7 5 7 5V7z'></path><rect x='1' y='5' width='15' height='14' rx='2' ry='2'></rect></svg>",
                "photo_folder": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2z'></path><circle cx='12' cy='13' r='4'></circle></svg>",
                "timeline_toggle": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='9' y1='3' x2='9' y2='21'></line><path d='M3 3h6v18H3z' fill='#00f5d4' fill-opacity='0.2'></path></svg>",
                "grid_1x1": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect></svg>",
                "grid_1x2": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='12' y1='3' x2='12' y2='21'></line></svg>",
                "grid_2x1": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='3' y1='12' x2='21' y2='12'></line></svg>",
                "grid_2x2": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='3' width='18' height='18' rx='2' ry='2'></rect><line x1='12' y1='3' x2='12' y2='21'></line><line x1='3' y1='12' x2='21' y2='12'></line></svg>",
                "forward": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='13 19 22 12 13 5'></polyline><polyline points='2 19 11 12 2 5'></polyline></svg>",
                "rewind": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='11 19 2 12 11 5'></polyline><polyline points='22 19 13 12 22 5'></polyline></svg>",
                "trash": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#ff3333' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='3 6 5 6 21 6'></polyline><path d='M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6m3 0V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2'></path><line x1='10' y1='11' x2='10' y2='17'></line><line x1='14' y1='11' x2='14' y2='17'></line></svg>",
                "warning": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#eab308' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3Z'></path><line x1='12' y1='9' x2='12' y2='13'></line><line x1='12' y1='17' x2='12.01' y2='17'></line></svg>",
                "calendar": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line></svg>",
                "prev_day": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='15 18 9 12 15 6'></polyline></svg>",
                "next_day": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><polyline points='9 18 15 12 9 6'></polyline></svg>",
                "calendar_select": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><path d='M8 14h.01M12 14h.01M16 14h.01M8 18h.01M12 18h.01M16 18h.01'></path></svg>",
                "today": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><circle cx='12' cy='16' r='2' fill='#00f5d4'></circle></svg>",
                "refresh_recordings": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M23 4v6h-6'></path><path d='M20.49 15a9 9 0 1 1-2.12-9.36L23 10'></path></svg>",
                "zoom_1h": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 14 14' opacity='0.4'></polyline><text x='12' y='15.5' font-family='sans-serif' font-size='9.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>1h</text></svg>",
                "zoom_8h": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 14 14' opacity='0.4'></polyline><text x='12' y='15.5' font-family='sans-serif' font-size='9.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>8h</text></svg>",
                "zoom_24h": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='3' y='4' width='18' height='18' rx='2' ry='2'></rect><line x1='16' y1='2' x2='16' y2='6'></line><line x1='8' y1='2' x2='8' y2='6'></line><line x1='3' y1='10' x2='21' y2='10'></line><text x='12' y='18' font-family='sans-serif' font-size='8.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>24h</text></svg>",
                "timeline_center": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><circle cx='12' cy='12' r='3'></circle><line x1='12' y1='1' x2='12' y2='4'></line><line x1='12' y1='20' x2='12' y2='23'></line><line x1='1' y1='12' x2='4' y2='12'></line><line x1='20' y1='12' x2='23' y2='12'></line></svg>",
                "speed_1x": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><text x='12' y='16' font-family='sans-serif' font-size='10.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>1x</text></svg>",
                "speed_2x": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><text x='12' y='16' font-family='sans-serif' font-size='10.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>2x</text></svg>",
                "speed_4x": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><text x='12' y='16' font-family='sans-serif' font-size='10.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>4x</text></svg>",
                "speed_6x": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><text x='12' y='16' font-family='sans-serif' font-size='10.5' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>6x</text></svg>",
                "download": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4'></path><polyline points='7 10 12 15 17 10'></polyline><line x1='12' y1='15' x2='12' y2='3'></line></svg>",
                "jump_back_60": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>60</text></svg>",
                "jump_back_45": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>45</text></svg>",
                "jump_back_15": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 0 6.36 2.64'></path><polyline points='12 7 12 3 8 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>15</text></svg>",
                "jump_forward_15": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>15</text></svg>",
                "jump_forward_45": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>45</text></svg>",
                "jump_forward_60": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><path d='M12 3a9 9 0 1 1-6.36 2.64'></path><polyline points='12 7 12 3 16 3'></polyline><text x='12' y='15' font-family='sans-serif' font-size='9' font-weight='bold' fill='#00f5d4' stroke='none' text-anchor='middle'>60</text></svg>",
                "timeline": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline></svg>",
                "timeline_show": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline></svg>",
                "timeline_hide": "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#00f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><circle cx='12' cy='12' r='10'></circle><polyline points='12 6 12 12 16 14'></polyline><line x1='4' y1='4' x2='20' y2='20'></line></svg>"
            };
            var svg = svgs[n];
            if (!svg) return "";
            var base64 = Qt.btoa(svg);
            return "<img src='data:image/svg+xml;base64," + base64 + "' width='16' height='16' align='middle' />";
        }
        
        // Normalise line endings
        var content = md.replace(/\r\n/g, "\n").replace(/\n{3,}/g, "\n\n");
        
        // Escape HTML special characters to prevent QML parsing errors
        var html = content
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;");
            
        // Replace {ICON:name} placeholders with base64 embedded SVGs
        html = html.replace(/\{ICON:(.*?)\}/g, function(match, iconName) {
            return getIconHtml(iconName);
        });
            
        // Headers: # Header -> <h1>Header</h1> (lower margins to fix chapter spacing)
        html = html.replace(/^#\s+(.+)$/gm, "<h1 style='color: #00f5d4; font-size: 18px; font-weight: bold; margin-top: 14px; margin-bottom: 6px;'>$1</h1>");
        html = html.replace(/^##\s+(.+)$/gm, "<h2 style='color: #00f5d4; font-size: 15px; font-weight: bold; margin-top: 12px; margin-bottom: 4px;'>$1</h2>");
        html = html.replace(/^###\s+(.+)$/gm, "<h3 style='color: #ff7a00; font-size: 12px; font-weight: bold; margin-top: 10px; margin-bottom: 2px;'>$1</h3>");
        
        // Bold: **text** -> <b>text</b>
        html = html.replace(/\*\*(.*?)\*\*/g, "<b>$1</b>");
        
        // Markdown Links: [text](#link) -> <a href='#link'>text</a>
        html = html.replace(/\[(.*?)\]\((.*?)\)/g, "<a href='$2' style='color: #00f5d4; text-decoration: none; font-weight: bold;'>$1</a>");
        
        // Code blocks: ```bash ... ``` -> <pre>...</pre>
        html = html.replace(/```(?:bash|js|json)?([\s\S]*?)```/g, "<pre style='background-color: #141a21; color: #eeeeee; padding: 8px; border-radius: 4px; font-family: monospace; line-height: 130%;'>$1</pre>");
        
        // Inline code: `code` -> <code>code</code>
        html = html.replace(/`(.*?)`/g, "<code style='background-color: #141a21; color: #ff7a00; padding: 1px 3px; border-radius: 2px; font-family: monospace;'>$1</code>");
        
        // Numbered lists: 1. item -> <div style='color: #eeeeee; margin-left: 12px; margin-bottom: 3px;'>1. item</div>
        html = html.replace(/^\s*(\d+)\.\s+(.+)$/gm, "<div style='color: #eeeeee; margin-left: 12px; margin-bottom: 3px;'>$1. $2</div>");

        // Bullet lists: * item or - item -> <li>item</li>
        html = html.replace(/^\s*[\*\-]\s+(.+)$/gm, "<li style='color: #eeeeee; margin-left: 12px; margin-bottom: 3px;'>$1</li>");
        
        // Horizontal rule: --- -> <hr>
        html = html.replace(/^---$/gm, "<hr style='border: none; border-top: 1px solid #2a3540; margin: 10px 0;'/>");
        
        // Tighten paragraph line breaks (single <br/> for \n\n instead of double)
        html = html.replace(/\n\n/g, "<br/>");
        
        // Clean up redundant breaks around headers, code blocks and horizontal rules
        html = html.replace(/(<\/h[1-3]>|<\/pre>|<hr[^>]*\/?>)\s*(?:<br\s*\/?>\s*)+/gi, "$1");
        html = html.replace(/(?:<br\s*\/?>\s*)+(<h[1-3][^>]*>|<pre[^>]*>|<hr[^>]*\/?>)/gi, "$1");
        
        return html;
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        anchors.margins: 20
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        contentWidth: width
        contentHeight: sectionCol.implicitHeight

        ScrollBar.vertical: ScrollBar {
            policy: scroll.contentHeight > scroll.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: sectionCol
            width: scroll.width - 16

            Repeater {
                id: sectionRepeater
                model: manualView.sections

                Text {
                    property string sectionSlug: modelData.slug || ""
                    width: sectionCol.width
                    text: modelData.html || ""
                    textFormat: Text.RichText
                    wrapMode: Text.WordWrap
                    color: "#eeeeee"
                    font {
                        pixelSize: 13
                        family: "sans-serif"
                    }
                    lineHeight: 1.3
                    onLinkActivated: manualView.followLink(link)
                }
            }
        }
    }
}
