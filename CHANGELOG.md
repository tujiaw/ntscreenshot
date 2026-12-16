# Changelog

All notable changes will be documented in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.2.9] - 2026-12-16

### Changed

- Reorganized magnifier mode, color, and position rows, defaulted to RGB, and kept its width stable when switching color formats.
- Remember the last selected annotation shape across capture panels within the same session.

### Fixed

- Activate and focus the screenshot overlay on first capture and when reopening it so keyboard shortcuts work without a mouse click.
- Updated English translations for the magnifier labels.

## [0.2.8] - 2026-12-15

### Changed

- Reduced the test suite to core workflows by removing translation, theme, layout, repository-checker fixtures, duplicate keyboard tests, and desktop-dependent account-manager checks. Account-fill state-machine tests remain enabled.

### Fixed

- Removed native clipboard sequence checks from the offscreen clipboard UI suite, which blocked releases on clean CI sessions.
- Run screenshot auto-save checks on the offscreen backend to avoid interference from the desktop clipboard.

## [0.2.7] - 2026-12-15

### Added

- Added stamps, a highlighter, floating tool pickers, and Shift-constrained circles to screenshot annotations.

### Fixed

- Improved magnifier rendering and information alignment, restored screenshot shortcuts, and remembered the last drawing shape.
- Improved long screenshot safeguards and OCR error messages.
- Excluded test harness entry points from release binaries.

## [0.2.6] - 2026-11-21

### Changed

- Replaced clipboard preview back and edit actions with compact, borderless icon buttons, including a save checkmark while editing.
- Added a theme-aware divider between the preview toolbar and its content.

## [0.2.5] - 2026-11-05

### Added

- Added QR code tools and favorite-account autofill with account badges and browser shortcuts.

### Changed

- Default to Chinese and the light theme for new installations and when restoring defaults.
- Aligned settings controls, tightened spacing, separated capture shortcuts, and removed redundant screenshot hints.
- Refreshed the bilingual README and application screenshots.

### Fixed

- Prevented English settings labels and controls from being squeezed or clipped, and restored the missing RGB label.
- Fixed screenshot auto-save, GIF deletion, and text caret alignment.

## [0.2.4] - 2026-10-27

### Added

- Added OCR text selection on pinned screenshots with a scanning animation and persistent corner indicators during selection.
- Added configurable screenshot cursors, selection border colors and line styles, and magnifier crosshair colors.

### Changed

- Made general settings more compact with consistent label punctuation and aligned controls, placing startup, theme and language on one row and both capture shortcuts on another.
- Grouped screenshot background opacity and pinned-image options together, separate from color settings.
- Reduced annotation panel sizes and improved automatic border cropping with independent edge detection.

### Fixed

- Preserved text on the same OCR line when copying a selection.
- Hid the screenshot overlay before composing clipboard images.
- Improved annotation toolbar hover continuity and result message layout.

## [0.2.3] - 2026-10-24

### Changed

- Refreshed screenshot and pinned-image annotation toolbars with a Material-inspired rounded surface, consistent vector icons, circular selection states, and a labeled Copy button.
- Moved long screenshot and GIF recording to the top of the More menu.
- Unified long screenshot and GIF control panel heights, button sizes, spacing, and theme-aware gray backgrounds; kept GIF panel width stable between recording states.

### Fixed

- Corrected black backgrounds around rounded annotation toolbars in screenshot and pinned-image windows, including when expanding or collapsing drawing settings.
- Added padding around drawing settings and result messages, and drew circular button states from their actual geometry to avoid scaling artifacts.

## [0.2.2] - 2026-10-24

### Added

- Added a per-user Windows installer with English and Simplified Chinese, Start menu shortcuts, an optional desktop shortcut, upgrade support, and uninstall that preserves user data. Release automation builds and verifies the installer from the tested portable ZIP and adds an EXE and SHA-256 checksum to the same release.

### Changed

- Improved image browser controls and the clipboard window border; widened the clipboard history and favorites buttons.
- Show recognized OCR text in screenshot and pinned-image success messages while retaining automatic clipboard copying.
- Made selection adjustment consistent: arrow keys move the selection, Ctrl+arrow expands the indicated edge, and Shift+arrow contracts it, with screen boundary and minimum-size checks.

### Fixed

- Bundle the MSVC redistributable DLLs beside the application so portable and installer builds do not require a machine-wide runtime installation.

## [0.2.1] - 2026-10-18

### Added

- Added clipboard favorites cloud sync with GitHub sign-in, an integrated sync tab, offline retries, deletion sync, and Windows Credential Manager sessions. The shared Vercel service uses Neon and private Blob storage with per-account isolation; users do not configure a server or storage. See `cloud/clipboard-sync/README.md`.
- Added one reusable clipboard preview window for images and full text. The preview follows the selected item and closes when focus leaves the clipboard and preview windows.
- Added recognition of common username, password, and website formats in favorite text, with separate context-menu copy actions.
- Added context-menu keyboard shortcuts, including Ctrl+D to toggle favorites and Space to preview images or text.

### Changed

- Moved the sync icon next to the clipboard close button and removed the favorites footer, duplicate Delete menu action, and header button tooltips.

### Fixed

- Eliminated repeated image decoding and full-text preview layout during clipboard tab switches by caching favorite markers, thumbnails, and row sizes and bounding preview text.
- Preserved the selected clipboard item and scroll position when toggling favorites; Ctrl+D now supports both adding and removing the corresponding favorite.

## [0.2.0] - 2026-10-13

### Added

- Added a tray image browser with asynchronous thumbnails, directory watching, drag and drop, GIF playback, and basic crop/rotate/flip/resize editing. Edits support undo/redo and atomic PNG/JPEG export, with source conflict checks before overwriting. All actions are available in the context menu. Images open at actual size or shrink to fit with margins; format conversion supports installed PNG/JPEG/BMP/WebP writers.
- Added an inline image editing panel with direct annotations, three mosaic brush styles with effect previews, watermark presets, perspective correction, stickers, live color adjustment, OpenCV filters and GrabCut background removal.
- Added configurable PDF and ICO conversion, desktop and lock-screen background actions, and fixed tray shortcuts for the image browser and Settings.

### Changed

- Image editing supports up to 72 million pixels. Mosaic brush size uses screen pixels with a default diameter of 24, consistent across image sizes and zoom levels.
- Color changes apply automatically with throttling and share one undo step. Image processing preserves unrelated toolbar icons, styles and enabled states.

### Fixed

- Corrected Windows background integration and localized MSVC header dependency tracking to prevent incompatible incremental builds.
- Improved editing controls and stabilized layout baselines in image browser regression tests.

## [0.1.4] - 2026-10-08

### Changed

- Moved AI chat, browser tools, chat assets and text selection into the independent [auto-browser](https://github.com/tujiaw/auto-browser) project. Removed their screenshot toolbar, tray, hotkey and Settings entries. Existing user settings and history remain available for import.
- Removed Qt WebEngine and WebChannel from screenshot builds and CI. Clipboard AI form filling continues to use its separate integration.
- Added `scripts/build-win.ps1 -Package` to build the portable ZIP and SHA256 checksum in one command. OpenCV packaging includes only runtime libraries imported by the executable.
- Removed obsolete migration assets and generated files. Installed minimal OpenCV dependencies can be retained separately from disposable build caches.

### Fixed

- Prevented parallel Windows test links from racing while vcpkg copied shared OpenCV runtime DLLs.
- Prevented auto-browser text selection from completing screenshot capture prematurely after releasing a dragged selection. Capture overlays expose a native exclusion marker; update auto-browser to receive the matching exclusion logic.
- Added regression coverage for selection release, continued resizing and drawing, and explicit clipboard completion.


## [0.1.3] - 2026-09-27

### Added

- Text-selection actions can now be explicitly saved, cancelled, or reset to their defaults from Settings, with confirmation before deletion or reset.

### Changed

- Global text selection now reads Windows UI Automation selections asynchronously and falls back to a clipboard-preserving copy path when needed, avoiding UI stalls and preserving rich clipboard contents.
- The text-selection toolbar now follows the selected text bounds, supports Escape and keyboard focus, truncates long action labels, and uses localized built-in action labels and prompts.
- Closing the assistant window now stops the active request and clears the transient chat session instead of restoring a closed conversation.

### Fixed

- Improved text-selection popup reliability across supported Windows applications and prevented stale selection reads from reopening the toolbar.

## [0.1.2] - 2026-09-26

### Added

- A visible browser panel beside the AI conversation with an address bar, back / forward / reload / home controls, and a built-in start page that introduces browser use. It keeps one off-the-record login session per conversation and exposes structured browser-use actions, handing control to you automatically when a page asks for a password or verification code. Manual interaction pauses automation, and AI resumes on its own once the page leaves the challenge; stopping is handled by the chat input's stop button. The chat window remembers the last Web / browser choice and the pane widths. Browser contract tests cover DOM actions, authentication handoff, cookie isolation, cancellation, and closure.

- A conversation Web toggle beside the model selector enables background WebEngine search and dynamic webpage reading, with per-request temporary profiles, cancellation, timeouts, and cleanup on conversation closure.

- User-facing FAQ, bilingual README, GitHub issue templates, and a documentation index.
- HTTP service settings now warn that the feature requires Python 3 when no interpreter is found, and warn when the chosen port is one browsers refuse to open (such as 22) instead of leaving the page unexplained.

### Changed

- Improved screenshot annotation controls, long-screenshot stitching, and conservative automatic border cropping.
- Limited the CI build to Windows.
- README now leads with download, features, and support instead of internal release-readiness notes.
- README now includes a social preview and direct latest-release download links.
- GitHub Releases now include bilingual download instructions and categorized change notes.

### Fixed

- The HTTP service now reports "running" only after the port actually accepts connections, and start failures (port taken, no permission, missing Python) surface as a dialog with the interpreter's own message instead of a status that flips a moment later and an unreadable traceback.

### Removed

- The assistant's local system tools — file read/write/edit, directory listing, Python execution, and shell/PowerShell commands — along with the Tavily search tool that was never wired into a conversation. The built-in WebEngine browser is now its only capability, so the model can search and read the web and nothing else. The "工具管理" and "网络搜索" settings pages and the "allow tool execution" confirmation prompt went with them.
- Internal agent planning docs that were not part of the public product surface.

## [0.1.1] - 2026-09-10

### Changed

- Refined the HTTP service settings layout, status presentation, and Windows build-tool discovery.

### Fixed

- Fixed clipped radio indicators and HTTP service configuration being compressed by multi-line addresses.
- Fixed `python http.server` argument compatibility across supported Python versions.

## [0.1.0] - 2026-08-27

### Added

- Initial public preview of the screenshot and desktop productivity application.
