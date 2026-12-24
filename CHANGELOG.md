# Changelog

Entries start at 0.3.1; earlier releases are described by their tags.

## 0.4.4

- added the Community Toolkit `Segmented`, `SettingsCard`, and
  `SettingsExpander` controls, with *Segmented* and *SettingsCard & Expander*
  pages in all galleries (#26);
- brought the existing controls closer to WinUI: text input headers,
  descriptions, and selection; `NumberBox` expressions and spin button placement;
  `ToggleSwitch` on / off content; `RadioButton` groups; `Slider` headers and
  thumb tooltips; scroll bar visibility and scroll modes; `CalendarView` density
  bars and blackout dates; the `ColorPicker` ring spectrum; `NavigationView`
  badges and pane events; and `TabView` width and close button modes;
- added flyout placement and show modes, submenus, toggle and radio menu items,
  and opening / opened / closing / closed events for flyouts, menus, dialogs, and
  teaching tips;
- system, tray, and `TextBox` context menus now follow the dark theme on Windows
  10 1903 and later (#23, #24);
- added multi-column `TreeView` rows, header rows, and custom row content, and
  the `xentaskmgr` task manager example;
- added image resources from raw pixels (`flux_image_respixels`,
  `flux_image_resupdate`, `flux_image_resfree`);
- fixed pages freezing after the node table grew while a control was being
  created: node records now keep a stable address (#27, #28);
- fixed overlay closing, and exposed slot content to UI Automation;
- gallery samples now keep separate state for each control;
- control event subscriptions are indexed, node teardown sweeps properties once,
  and the render cache is smaller;
- mingw release builds no longer carry unwind tables, which makes the executables
  smaller. Configure with `--unwind=y` to keep them;
- the Go binding has a redesigned declarative API, and all five bindings and
  their galleries cover the new controls.

### Breaking changes

| Change | Migration |
| --- | --- |
| `NumberBox` spin buttons are hidden by default and `hide_spin` is replaced by `spin` | Set `.spin = XTK_SPIN_INLINE` to keep them visible |
| `ToggleSwitch` shows `On` / `Off` beside the track by default | Set `.on_content` and `.off_content` to `""` to hide the text |
| `flux_tooltip_hover` is replaced by `flux_tooltip_request` / `flux_tooltip_leave`; `FLUX_TOOLTIP_DELAY_MS` and `FLUX_TOOLTIP_OFFSET` are removed | Fill a `FluxTooltipRequest`; the delay now follows the system hover time |
| `FLUX_MENU_MAX_ITEMS` is removed | Drop the constant; menus have no fixed item limit |
| `flux_menu_dismiss` and `flux_menu_dismissall` return `bool` | Check for `false` when a closing callback can keep the menu open |
| The Go binding has a new declarative API | Port views to the element structs; see the Go examples |

## 0.4.3

- implemented Direct2D `ID2D1PathGeometry` (`ID2D1GeometrySink`) and
  `ID2D1StrokeStyle` replay with geometry/stroke caching in
  `flux_dl_replay.c` for general vector paths, two-radius rounded rectangles,
  stroke caps/joins/miter limits, dash arrays, and solid or linear-gradient
  fills and strokes;
- added the six standard WinUI vector `Shapes` (`Rectangle`, `Ellipse`,
  `Line`, `Polyline`, `Polygon`, `Path`) with WinUI `CShape` `Stretch`
  (`None`, `Fill`, `Uniform`, `UniformToFill`) measure/arrange semantics and a
  full SVG `Path.Data` parser (including `F0` / `F1` fill-rule prefixes and all
  absolute/relative commands), plus `Canvas` encoded display-list replay, and
  added the *Shapes & Canvas* page to all galleries;
- added `ListView`, `ListBox`, `GridView`, and `ItemsView` multi-selection and
  marquee closed-interval projection (`XTK_PROP_SELECTED_RANGES`), programmatic
  interval updates, and `XTK_EVENT_SELECT_RANGES` notifications carrying
  `(ranges, count, lead)`;
- fixed `Expander` expand/collapse stutter by toggling content visibility via
  `xent_setcollapsed` instead of detaching/re-attaching child subtrees,
  sampling content height post-layout, respecting `flux_animations_enabled()`,
  and matching WinUI `Expander.xaml` spline timings (333 ms `KeySpline(0,0,0,1)`
  expand, 167 ms `KeySpline(1,1,0,1)` collapse);
- added generic declarative `ContextFlyout` (`menufly` / `xtk_context_menu`)
  support on arbitrary containers, cards, and `ListView` rows, triggered via
  right-click, `Shift+F10`, or the Context Menu key;
- added horizontal scroll synchronization between `colheader` and virtualized
  `ListView` / `GridView` (`XTK_PROP_CONTENT_WIDTH`, controlled `x`/`y` scroll
  offsets, `XtkScrollPos` scroll notifications, and `Shift + wheel` horizontal
  scrolling), and updated the *Details header* gallery pages;
- updated SDK packaging (`tools/dist.lua`) with `-fno-unwind-tables`,
  `-fno-asynchronous-unwind-tables`, and `arm64` `-fno-jump-tables` to enable
  `xent-go` zero-CGO `.syso` static linking on `x86_64` and `arm64`;
- normalized public and internal C symbol names, unified `fluxent` / `FluXent`
  casing across source, examples, and galleries, and eliminated all Clang 23
  and MSVC library build warnings.

### Breaking changes

| Change | Migration |
| --- | --- |
| `flux_motion_set_implicit` / `_theme_transition` / `_opacity` / `_translation` / `_scale` / `_rotation` / `_pivot` renamed to `flux_motion_setimplicit` / `setthemetransition` / `setopacity` / `settranslation` / `setscale` / `setrotation` / `setpivot` | Update `flux_motion.h` callers |
| `flux_motion_connected_prepare` / `_start` / `_cancel` renamed to `flux_conn_prepare` / `flux_conn_start` / `flux_conn_cancel` | Update connected-animation callers |
| `flux_taskbar_set_progress` / `_overlay` / `_buttons` renamed to `flux_taskbar_setprogress` / `flux_taskbar_setoverlay` / `flux_taskbar_setbuttons` | Update taskbar integration callers |
| `flux_theme_animations_enabled` / `flux_set_animations_override` renamed to `flux_theme_animated` / `flux_anim_override` | Update theme animation preference callers |
| `FluxNodeData` renamed to `FluxNodeRec` in `flux_node_store.h`, `flux_input.h`, and `flux_tooltip.h` | Update store/input/tooltip consumers |

## 0.4.2

- added multilingual text layout, word breaking, and accessibility culture:
  `XTK_PROP_LANG` (`FluxTextStyle.locale`) inherits through the tree,
  attached popups and overlays into DirectWrite `CreateTextFormat` and the
  format/layout caches (selecting regional CJK glyph variants and line breaking
  for `zh-Hans`, `zh-Hant`, `ja`, `ko`, etc.); `XentTextMeasureReq.direction`
  passes RTL reading direction through text measurement;
- `TextBox` word navigation, selection, and word deletion now use WinRT's
  `Windows.Data.Text.SelectableWordsSegmenter` keyed by `xent_resolved_lang`
  for unspaced scripts (Chinese, Japanese, Thai, etc.) with combining marks
  and supplementary codepoints, falling back to character classification on
  failure; `flux_text_hittest` advances by `htm.length` on trailing hits so
  surrogate pairs are not split;
- UI Automation exposes `xent_resolved_lang` via `LocaleNameToLCID` as the
  `Culture` property when `FLUX_A11Y_CULTURE` is not set; added the
  `multilang_inbox` example and multilingual sections in Gallery Typography
  and TextBox;
- extended `FluxKey` to cover `A`–`Z`, `D0`–`D9`, numpad keys, `F1`–`F12`,
  `Meta`, `CapsLock`, `Insert`, and common punctuation keys matching
  `XtkKeyCode`. Key presses and releases route `XTK_EVENT_KEY_DOWN` /
  `XTK_EVENT_KEY_UP` (with `Shift` / `Ctrl` / `Alt` / `Meta` / `Repeat`
  modifiers) to the focused node (or modal/window root) before default control
  handling; consuming `KEY_DOWN` suppresses the matching `WM_CHAR`, and
  consuming `KEY_UP` cancels any active key press state;
- added `XTK_PROP_TAB_STOP`, `XTK_PROP_TAB_INDEX`, and `XTK_PROP_TAB_NAV`
  (`Local`, `Cycle`, `Once`), supporting scoped `tab_index` chunk ordering,
  `Cycle` wrapping, `Once` groups, forwarding focus attributes to composite
  inner editors (`ComboBox`, `AutoSuggestBox`, `Expander`), and dropping stale
  focus when a node becomes non-focusable or sets `tab_stop = false`;
- multiline `TextBox` controls without an explicit height now measure height
  from their text content (minimum 32 DIP), hide the single-line clear button,
  align text and caret from the top edge uniformly across single- and
  multiline modes, and ignore `'\t'` in `WM_CHAR`;
- fixed `CheckBox`, `RadioButton`, and `ToggleSwitch` reparenting (`retarget`)
  to refresh internal `ctx` / `node` pointers and preserve `tab_stop` /
  `tab_index` / `tab_nav` during node transfer; expanded partial-repaint dirty
  padding to 6 DIP for outer focus visuals, inset `SelectorBarItem` focus
  rectangles inside item bounds, and added `FLUX_HIGH_CONTRAST=1` to force the
  dark high-contrast palette for testing;
- `release.yml` now builds and attaches the `x86_64` and `arm64` SDK archives
  (`xmake dist`) alongside the 4 Gallery executables using the `CHANGELOG.md`
  section as release notes, and drops `installer_wizard`.

### Breaking changes

| Change | Migration |
| --- | --- |
| `FluxTextStyle` includes `locale` | Rebuild callers that pass or embed `FluxTextStyle` and zero-initialize unused fields |
| `FluxKey` inserts keys across the enum (`META`, `CAPS_LOCK`, `INSERT`, `D0`–`D9`, `B`–`Z`, numpad, `F1`–`F12`, punctuation) | Recompile consumers and avoid storing numeric `FluxKey` values |

## 0.4.1

- added implicit transitions, enter and exit animations, Frame page
  navigation and connected animations (`flux_motion.h`); animations follow the
  system setting for reduced motion;
- added the `FontIcon` control and `font_family` support;
- added hot reload for development builds (`dev/include/fluxent/flux_hot.h`,
  not part of the release package): `flux_run_hot` swaps the view module of a
  running declarative app, `flux_hot_page_open` does the same for an
  imperative page, and `flux_hot_reload` reloads on demand. A changed model
  layout or ABI is reported on the command line and the old module keeps
  running. The two gallery apps build as a host and a view module with
  `xmake f --hot=y`;
- the app owns one Direct3D, Direct2D and DirectWrite device that popups and
  tooltips share, text layouts and display lists are cached, and UI
  Automation notifications are driven by changes instead of walking the
  whole tree each frame; the pointer no longer redraws the window unless the
  hovered node, the cursor or an interaction state changes;
- fixed switching the window backdrop: a window repaints in full when the
  material changes, and DWM and the app surface switch 80 ms apart, so the
  window no longer turns transparent or flashes;
- the minimize, maximize and close buttons that an integrated title bar draws
  appear in UI Automation as Button children of the title bar
  (Minimize, Maximize or Restore, Close) with Invoke;
- NumberBox without a range is unbounded and starts empty, as in WinUI;
- DWM backdrops work on chromeless windows that do not activate, popups paint
  their opening frame before they show, and surfaces and 1 px hairlines snap
  to whole pixels (from #14, #15, #16 and #17);
- controls drawn from a display list are placed on whole physical pixels: the
  translation that positions a node is rounded to the pixel grid, so a 1 DIP
  border no longer straddles three rows of pixels at 200% scaling;
- TabView reports a drag that changed the tab order with `XTK_EVENT_MOVE`
  (payload `from`, `to`). The app moves the item in its own list, as WinUI does
  with `TabItems`; until it does, selection and close events carry the visual
  position;
- SplitView follows WinUI's template for `PanePlacement = Right` (its own set
  of visual states, not a mirror): Inline content slides with the pane, a
  compact pane laid out for the open length shows its trailing strip, and the
  compact modes switch layout at once and animate with a transform. Slide
  directions flip under right-to-left;
- added the `Globe` and `Message` icons;
- removed the `a11y_conformance` example.

## 0.4.0

- PersonPicture defaults to 96 DIP and supports circular badge images.
  Badge text overrides the badge description in UI Automation.
- BreadcrumbBar overflow uses its own row and flyout styling, including the
  high-contrast border. Selecting an overflow item delivers the same event
  and original index as selecting an inline item.
- overlay and compact-overlay SplitView panes close on a pointer press
  outside the pane or Escape from within the SplitView. The closing press
  is consumed and the underlying content stays visible.
- added programmatic focus: `flux_app_setfocus(app, control)` moves keyboard
  focus to a control after the next layout pass, so a control created in the
  same transaction can take it, and `flux_app_focus(app)` reads it back. A
  control that cannot take focus itself (a container, an AutoSuggestBox) hands
  it to its first focusable descendant in tab order, as WinUI's
  `Focus(Programmatic)` does; focus already inside the control stays put, and
  an open modal blocks focus from moving outside it. The input layer gains
  `flux_input_focuswithin` for the same lookup;
- a ContentDialog's control node now stays where the app put it, collapsed,
  and the dialog is drawn by a separate layer on the overlay that collapses
  while closed. Closing a dialog used to detach the control node from its
  parent, so inserting or moving a sibling before it failed the transaction
  with `XTK_BATCH_ERR_VALIDATION`. Rendering, hit testing, tab order,
  DirectManipulation and UI Automation skip collapsed subtrees;
- added right-to-left UI. `XTK_PROP_FLOW_DIRECTION` on a node mirrors its
  subtree; on the host root it also sets the overlay's direction. Controls draw
  in LTR and their display lists are mirrored, pointer coordinates reach them
  mirrored, and Left / Right keys swap while focus is in an RTL control. Text
  uses DirectWrite's RTL reading direction, including TextBox and TextBlock
  hit testing, selection and IME placement. As in WinUI, the arrows of
  FlipView, PagerControl, PipsPager, the scroll bars, TabView scrolling, the
  title bar and submenus flip, BreadcrumbBar switches to its RTL chevron, and
  TreeView's chevron does not flip. Popups, menus and tooltips take their
  owner's direction (`flux_popup_setrtl`, `flux_menu_setrtl`,
  `flux_tooltip_setrtl`): left and right placements swap, submenus open to the
  left, and TeachingTip mirrors its placement as WinUI does. Horizontal
  scrolling starts at the right, and the title bar's window regions mirror.
  Composition mode's horizontal scrolling stays LTR.
- added NavigationView's Top layout, runtime pane mode changes, and child
  flyouts for compact panes. Overflow and child flyouts scroll when their
  contents exceed the available height. Directional keys move focus across
  the Top pane, and keyboard-opened flyouts take focus and return it to
  their anchor on Escape.
- NavigationView shows a built-in Settings item in the footer. Its name is
  the English string "Settings", its automation id is `SettingsItem`, and
  its icon is the Settings symbol. On Top it is icon-only and is never moved
  into the overflow. Selecting it reports index `-2`. Hiding it while
  selected keeps that index and moves focus to the page content. A footer
  item the application also names Settings remains a separate item.
- NavigationView accepts a pane title and slots for the header, custom
  content, pane footer, and search. An AutoSuggestBox parented to the
  NavigationView fills the search slot. Top overflow measures those columns
  from their content width. The custom column keeps a 48 DIP minimum, and
  the Settings icon's 40 DIP width counts with the footer.
- added `flux_nav_add_footer_header` for a group header among the footer
  items. Like menu headers, it collapses while the compact pane is closed.
- NavigationView's left pane geometry follows WinUI. The SplitView pane
  border offsets the pane content grid by 1 DIP, which places item
  backgrounds 4 DIP from the pane edges and the search box 16 DIP from them.
  The row beside the pane toggle button is at least 40 DIP high, and the
  pane header starts after the button. Item lists have 2 DIP top and bottom
  insets, and labels start 4 DIP after the icon column. Group header text is
  16 DIP from the pane edge. The toggle button keeps its 4,2 padding, and the
  pane title is vertically centred inside it. The overflow separator spans
  the pane. The footer viewport height follows WinUI's `UpdatePaneLayout`,
  which no longer subtracts the pane footer from the footer items' share.
- NavigationView and Expander use the AnimatedChevronUpDownSmall paths and
  transitions. ComboBox uses the AnimatedChevronDownSmall path and its press
  and release animation. These settle directly when Windows animations are
  disabled.
- added six edge-aligned `FluxPlacement` values for flyouts. The existing
  values keep their numeric representation.
- Windows contrast themes supply the system palette and render window and
  popup surfaces without Mica or Acrylic. WinUI contrast resources drive
  control states, borders, and focus visuals across buttons, menus, navigation,
  lists, tabs, sliders, progress indicators, pickers, and scroll bars.
  Text entry fields use the system window palette, a 2 DIP focused border,
  and system highlight colors for selection and selected text.
- Tab navigation honors explicit indices and tree order, skips hidden and
  disabled subtrees, and cycles within an open dialog. Closing a dialog
  restores focus to the previously focused control.
- UI Automation now exposes text ranges, virtualized items, and grid and table
  navigation. Popup items participate in their owner's automation tree. Apps
  can raise automation events and notifications with `flux_app_raiseevent`
  and `flux_app_raisenotification`.
- `FluxTextStyle.rtl` sets reading direction for direct text API calls.
  `flux_text_lines` returns positions and heights for the laid-out lines.
- PagerControl keeps 32-bit page indices in labels, hit testing, and UI
  Automation. Page buttons grow to fit large numbers. NumberBox and button
  panel modes avoid building an unused list of ComboBox entries.
- Menu flyouts expose keyboard focus on their enabled items to UI Automation.
  Moving focus scrolls long menus, and Escape returns focus one menu level
  at a time.
  Space and Enter show the pressed state and invoke menu commands on release.
- added the Win32 window accelerator table and Alt access keys. KeyTips
  follow the visible controls, menu items and CommandBar overflow. A
  ContentDialog highlights its configured default button and uses it when
  focused content leaves Enter unhandled.
- added Windows taskbar progress, overlay icons and thumbnail buttons,
  notification-area icons with native menus, and desktop toast submission.
- an extended title bar keeps `WS_CAPTION`, so DWM plays the minimize,
  maximize and restore animations again. It drops `WS_SYSMENU` instead: with
  it, Windows opens Snap Layouts only over its own caption buttons, which the
  frame no longer has room for. The frame extends one pixel into the client
  area instead of 48, so DWM draws no caption buttons behind the title bar's.
  Without `WS_SYSMENU`, DefWindowProc no longer opens the system menu, so the
  window opens it on Alt+Space itself.
- right-clicking the title bar opens the system menu, and Alt+F4 closes the
  window. The right-click became `WM_CONTEXTMENU`, which goes to the controls,
  and key messages never reached DefWindowProc.

### Breaking changes

| Change | Migration |
| --- | --- |
| `flux_host_setfocus` / `flux_host_focus` removed; they never moved keyboard focus | `flux_app_setfocus` / `flux_app_focus` |
| `FluxNavPaneDisplayMode` follows WinUI's order (Auto, Left, Top, LeftCompact, LeftMinimal) | Use named modes and migrate any stored numeric values |
| `FluxThemeColors` includes the resolved Windows contrast colors | Rebuild consumers that allocate or pass `FluxThemeColors` |
| `FluxMenuItemDef` includes an optional `access_key` | Rebuild consumers that pass `FluxMenuItemDef` |
| `FluxTextStyle` includes `rtl` | Rebuild consumers that embed or pass the struct. Set `rtl` for right-to-left text |
| NavigationView shows a built-in Settings item and selection can be `-2` | Hide it with `XTK_PROP_SETTINGS_VISIBLE` set to false. `-1` is still no selection. Do not treat every negative index as empty |

## 0.3.3

- made every control a `FluxControlModule` (`fluxent/flux_controls.h`). A
  program registers the controls it creates with `flux_controls_use(&flux_ctrl_<name>)`
  or all of them with `flux_controls_all()`; a module registers the controls it
  builds internally. Nothing outside the registry references control code, so
  the linker drops unregistered controls: titlebar_demo went from 780 KB to
  388 KB, the oxent examples from 1.08 MB to 0.69 MB, and the zxent examples
  from 1.30 MB to 0.91 MB. Creating an unregistered type fails the transaction
  with `XTK_BATCH_ERR_BACKEND`;
- added CommandBar, AppBarButton, AppBarToggleButton and AppBarSeparator,
  ported from WinUI: closed display modes, label positions, an overflow menu
  for secondary commands, dynamic overflow with `DynamicOverflowOrder`, and
  keyboard navigation. New props `IS_STICKY`, `CLOSED_DISPLAY_MODE`,
  `DEFAULT_LABEL_POSITION`, `OVERFLOW_BUTTON_VISIBILITY`, `DYNAMIC_OVERFLOW`,
  `SECONDARY`, `DYNAMIC_OVERFLOW_ORDER`, `LABEL_POSITION`, `ACCELERATOR_TEXT`;
  new event `OPEN`; new theme color `card_stroke_solid`;
- measured variable-height rows in List, ListBox and ItemsRepeater: with
  `ITEM_HEIGHT` 0 realized rows are stacked at their measured height and the
  rest are estimated from the average of the last 1000 measured rows, as in
  WinUI's ItemsStackPanel;
- added ListView grouping: `XTK_PROP_GROUPS` (int32 group sizes) and the
  `GroupHeader` control, with WinUI's inline sticky headers. A grouped list
  realizes rows (headers and items interleaved) and prepends the current
  group's header when the window starts inside a group; `xtk_list_row` maps a
  row to its group and item. GridView groups too: each group starts a new row
  of cells under its header. New theme color `base_low`;
- inherited `FontSize` and `FontWeight` through the tree (xent-core): a NaN
  size or 0 weight inherits from the nearest ancestor, defaulting to 14 / 400;
  `xtk_text` with `size` 0 or `XTK_FONT_INHERIT` inherits. Group headers set 20;
- added rectangle (rubber band) selection for Multiple and Extended lists,
  opt-in through `XTK_PROP_RECTANGLE_SELECTION`, following the Files app; a
  Shift+click in Multiple mode now deselects the range when the anchor is not
  selected, as in WinUI. New theme colors `system_accent`,
  `system_accent_light1`;
- decoded images on the thread pool instead of the render thread. An Image
  without a size measures to its natural size once the header is read. Added
  animated GIF and APNG playback, SVG sources (`.svg`, drawn with
  `ID2D1SvgDocument`) and `NineGrid` (`XTK_PROP_NINE_GRID_LEFT/TOP/RIGHT/BOTTOM`).
  Animations honour the file's loop count and start when each image loads;
  new events `IMAGE_OPENED` and `IMAGE_FAILED`;
- made `INTEGRATE_WINDOW` on a TitleBar extend the window's title bar; the
  property only recorded the flag, so the window kept its system title bar;
- clamped every ScrollViewer's offset to its range after layout, not only the
  ones that report scroll events;

### Breaking changes

| Change | Migration |
| --- | --- |
| Controls are no longer available implicitly | Call `flux_controls_all()` once before the first commit, or `flux_controls_use` per control |
| `xtk_list` / `xtk_listbox` / `xtk_repeater` default to measured rows (`itemh` 0) instead of 40 px | Set `itemh` to keep fixed-height rows |
| `ITEM_HEIGHT` 0 on a single-column list means measured rows, not 40 px | Set the height explicitly |
| Text nodes no longer default to an explicit 14 px / regular; they inherit | Set the size or weight on the text node when a parent sets a different one |

## 0.3.2

- replaced `FluxAppCfg.dark_mode` with `FluxAppCfg.theme` (`FluxThemeMode`).
  `FLUX_THEME_SYSTEM` is now 0, so a zero-initialised config follows the
  system. The mode drives both the DWM frame and the control palette, and only
  the system mode tracks a system theme change; previously the controls were
  always forced to follow the system while the frame used `dark_mode`;
- emitted `XTK_EVENT_REALIZE` from List, ListBox, GridView, ItemsRepeater and
  ItemsView when the visible window leaves the realized range, and honoured
  `XTK_PROP_REALIZED_FIRST`;
- implemented the change-stamp echo contract on the host: user events are
  stamped, mirrored properties record the revision, and stale stamped sets are
  dropped;
- implemented controlled scrolling on ScrollViewer. User scrolling is detected
  only from input sources (wheel, keyboard, scroll bar, touchpad) and from the
  InteractionTracker's Interacting/Inertia states, through an
  `IInteractionTrackerOwner` written in C; a set equal to the last reported
  position is accepted without moving, so inertia is never interrupted by the
  echo;
- added `flux_app_invoke` for posting work to the UI thread from any thread;
- gave publicly created Containers a vertical flex layout by default instead of
  absolute positioning;
- added the `xmake dist` task: per-architecture
  `xent-<ver>-<arch>-windows-gnu.zip` bundles with the public headers, one
  merged `libxent.a`, the import libraries common toolchains lack, and
  `xent.pc`;
- built release libraries without hidden visibility on mingw, so archives carry
  no `.drectve -exclude-symbols` directives that older linkers reject;
- added the CalendarView and ColorPicker pages to `gallery_decl`;
- **Fixed:** the installer log stopped following its end partway through, and
  stuttered when following resumed.

### Breaking changes

| Change | Migration |
|---|---|
| `FluxAppCfg.dark_mode` | remove it to follow the system, or set `.theme = FLUX_THEME_DARK` / `FLUX_THEME_LIGHT` |
| `FluxThemeMode` values reordered (`SYSTEM` = 0) | use the names, not the numbers |
| `flux_host_virtualize` and `FluxRealizeFn` removed | handle `XTK_EVENT_REALIZE` |
| public Containers default to flex column | set an absolute layout explicitly where positions were relied on |

## 0.3.1

- applied xent-core style runs to DirectWrite layouts by range, covering family,
  size, weight, stretch and slant;
- applied trimming policies through `DWRITE_TRIMMING`, with an ellipsis sign
  that inherits the face and size of the text it truncates;
- applied line limits by resolving them from line metrics, so a limited box is
  both clipped when drawn and sized to the lines it will actually show;
- implemented the `shape` backend slot: an `IDWriteTextRenderer` captures
  `DWRITE_GLYPH_RUN` callbacks into positioned glyph runs, with clusters
  reported as UTF-8 byte offsets and faces exposed as opaque font cookies;
- reported the first line's baseline to layout, replacing the assumption that a
  text node's baseline sits at 80% of its height;
- **Fixed:** measurement ignored the requested font family and always used the
  renderer default, so text in any other family was measured against the wrong
  font and drawn wider than its box;
- extended the layout cache key with the run array, trimming policy and line
  limit;
- consolidated UTF-8/UTF-16 conversion into `text/flux_utf.h`. The textbox and
  the text layer had grown separate implementations, and only one of them
  validated continuation bytes and rejected overlong or surrogate encodings —
  the two could disagree about where a character starts;
- split the text layer along its seams: encoding, style-to-DirectWrite mapping
  and layout configuration, the format/layout caches, the xent backend, and the
  public drawing and hit-test API;
- made `multiline` a real mode rather than a stored flag: the field now wraps,
  hangs from the top, scrolls vertically, hit-tests in two dimensions, breaks
  the line on Enter, and navigates by visual line — Up/Down keep the column they
  set out from, Home/End address the line, and Ctrl+Home/End the buffer;
- kept Up/Down as value steps on NumberBox, which is never multiline;
- **Fixed:** a read-only field drew no selection at all, so its text could be
  selected but never seen to be. Selection now renders; only the caret is
  suppressed;
- carried the line cap and trimming policy through the display list, so a static
  label's `max_lines` finally reaches the renderer that can honour it;
- implemented `selectable` on the static label: press, drag, double-click,
  Ctrl+A, Ctrl+C, and a highlight that clears when focus leaves;
- moved putting plain text on the clipboard out of the textbox and into
  `text/flux_clipboard.h`, where a label can reach it too;
- added the standalone ScrollBar, ported from WinUI's `ScrollBar_Partial.cpp`
  and `DefaultScrollBarStyle`: line buttons, page regions, thumb drag, the
  three indicator modes, and the range coercion RangeBase performs — including
  the un-clamped value it remembers, so widening a range restores what a
  narrower one had cut off;
- turned scroll bar geometry into a value model shared with the ScrollViewer
  overlay. Both now resolve the same range (minimum, maximum, value, viewport)
  into the same parts; what they keep apart is what drives the expansion and
  how wide the bar reads across its axis;
- extracted hold-to-repeat timing into `behavior/flux_repeat_timer.h`. The
  RepeatButton had the only implementation, and the scroll bar's line and page
  buttons need the same Delay/Interval behaviour;
- linked the `Windows.Globalization` bindings, so date and calendar arithmetic
  can come from the same `wg::Calendar` WinUI itself uses;
- added the LoopingSelector, ported from WinUI's `LoopingSelector_Partial.cpp`
  and the templates in `DateTimePickerFlyout_themeresources.xaml`: a wheel that
  snaps to whole items so the centred one is the selection, endless looping over
  a panel it re-centres as it drifts, navigation buttons that appear on hover
  and repeat while held, tap-to-centre, and the arrow, page and Home/End keys.
  Selection commits only once the view settles, so a wheel mid-flick highlights
  nothing, as WinUI's does;
- gave the scroll viewport an opt-in vertical snap interval, enforced by
  DirectManipulation itself, so a flick lands on a boundary instead of settling
  and then sliding to one;
- generalized overlay chrome: a control that paints over its own children (the
  `record_overlay` pass) can now declare `chrome_hit`, and the input layer walks
  up from the deepest hit to give that ancestor the hover and the press. Without
  it an overlay is visible but unreachable, which is why the ScrollViewer had to
  carry its own version of both halves;
- gave both galleries a ScrollBar page and a LoopingSelector page;
- rebuilt the ColorPicker from the WinUI template and sources: a 256-pixel
  spectrum whose axes and third-dimension blending match WinUI's bitmaps, the
  44-pixel preview, 12-pixel slider tracks with an 18-pixel thumb, RGB/HSV,
  opacity and hex entries that apply while typing and roll back on blur, and
  the More button, hidden by default as `IsMoreButtonVisible` is;
- let a precision touchpad pan the LoopingSelector and the CalendarView by its
  own deltas, settling on an item or a month once input stops, while wheel
  notches still step;
- **Fixed:** hover coordinates ignored scroll offsets, so a control that tests
  sub-regions against them (calendar, flip view, pager, rating, title bar, the
  textbox and combo buttons) rejected or misplaced clicks once its page was
  scrolled;
- **Fixed:** the CalendarView arrows paged from the first visible cell, which
  usually belongs to the previous month, so the next arrow often stayed put;
- **Fixed:** showing a TeachingTip while it was still closing reopened it after
  the close event had already been delivered, leaving the tip and its owner
  disagreeing; requests during the close animation are now ignored, as in
  WinUI;
- removed the DatePicker and TimePicker placeholder: with no value each column
  shows its own name, as WinUI does;
- applied the TextBox `multiline` and `read-only` properties and the static
  text line cap, trimming, wrapping and selection properties from the host;
  a selectable label takes focus so Ctrl+C reaches it;
- built a TreeView's checks from its model, deriving each parent from its
  children, instead of clearing them whenever the items were replaced;
- added `FluxAppCfg.on_stop`, called after the message loop ends and before the
  app is torn down, so a worker thread that posts with `flux_app_post` can be
  stopped while the app still exists;
- **Fixed:** Ctrl+A in a Multiple or Extended list compared the key with the
  character `'A'` instead of `FLUX_KEY_A`, so it never matched;
- **Fixed:** a single-selection list only reported a click and waited for the
  app to push the index back, so a list whose app did not (the imperative
  gallery) could never be selected. It now selects as WinUI's Selector does and
  then raises the event;
- **Fixed:** every static label took pointer input for text selection, so a click
  on a list or tree row's text never reached the row. Labels take input only
  when `selectable` is on, as a TextBlock does with `IsTextSelectionEnabled`;
- scrolled a multiline TextBox with the wheel and touchpad, chaining what it
  cannot use to the scroller around it; it used to move only with the caret, so
  a read-only one could not scroll at all;
- aligned the TreeView with WinUI's template (`docs/audit/audit-treeview.md`):
  rows are 32 pixels with the 3/5 content padding, the multi-select box is the
  CheckBox renderer itself with its own hover and press, and a checked row
  layers the selected fill over the hover fill;
- **Fixed:** a ScrollViewer's content was laid out like any flex child and,
  shrinking by default, was compressed to the viewport, so once it outgrew the
  viewport there was nothing to scroll. Scroll nodes are now scrollers, which
  is what WinUI's measure-with-infinity on the scrolling axis amounts to;
- added `examples/installer_wizard`, a six-page declarative setup wizard: a
  read-only multiline license, a destination folder with a stand-in folder
  dialog, a three-state component tree, an editable ComboBox, a DatePicker and
  a vertical Slider, a worker thread reporting progress into a scrolling log
  with a trimmed current-file line, and a selectable summary with a hyperlink.

### Known limitations

Deferred to 0.3.2:

- a declarative ScrollViewer's offset cannot be driven from the model, so a log
  that grows does not follow its end;
- trimming ends a line with the ellipsis; DirectWrite's path-delimiter trimming,
  which elides the middle of a path, is not exposed by `XentTextTrim`.

### Renamed

Public names now follow `<pkg>_<module>_<verbobject>` with `comp`/`ctrl` abbreviations.

| Old | New |
|---|---|
| `flux_host_bind_app` | `flux_host_bindapp` |
| `flux_host_register_component` | `flux_host_registercomp` |
| `flux_host_set_focus` | `flux_host_setfocus` |
| `flux_host_set_providers` | `flux_host_setproviders` |
| `flux_host_take_invalidations` | `flux_host_takeinvalid` |
| `flux_image_resource_path` | `flux_image_respath` |
| `flux_input_pointer_inside` | `flux_input_pointerinside` |
| `flux_popup_acrylic_active` | `flux_popup_acrylicactive` |
| `flux_popup_acrylic_tint` | `flux_popup_acrylictint` |
| `flux_popup_lightdismiss_visible` | `flux_popup_lightdismissvisible` |
| `flux_popup_set_content` | `flux_popup_setcontent` |
| `flux_popup_set_size` | `flux_popup_setsize` |
| `flux_popup_update_position` | `flux_popup_reposition` |
| `flux_tooltip_on_hover` | `flux_tooltip_hover` |
| `flux_tooltip_set_theme` | `flux_tooltip_settheme` |
| `flux_theme_get_colors` | `flux_theme_colors` |
| `flux_font_weight_numeric` | `flux_font_weightnum` |
| `flux_to_d2d_color` | `flux_color_tod2d` |
| `flux_input_setfocus_programmatic` | flux_input_setfocus(.., true)  (merged; `flux_input_setfocus` gained a `bool programmatic` parameter) |
| `include/fluxent/flux_graphics.h` | `include/fluxent/flux_gfx.h` |

### Removed

- removed the navigation trace (`flux_nav_trace_*`, `include/fluxent/flux_nav_trace.h`):
  a debugging aid that wrote a `*.nav_trace.*.log` file next to every
  executable that used fluxent.
