# Changelog

## 0.1.4 - 2026-12-29

- Size context menus to fit the current labels, shortcuts and Windows text size.
  Default rows start at 36 DIPs. Increase `maxHeight` to show more rows without scrolling.
- Preserve rich text formatting when a text box is disabled.
- Size dropdowns for scaled text. Measure the placeholder only when it is visible.
- Stop requesting animation frames while indeterminate progress is disabled.
- Refresh the background of a reused dropdown window after an appearance change.
- Keep slider endpoints fixed during a press and distinguish the unfilled track in high contrast.
- Show the switch drag preview in high contrast and keep disabled buttons still on hover.
- Detect mismatched Composia headers when loading the installed CMake package.

## 0.1.3 - 2026-12-29

- Keep the current row's focus cue above opaque content. This uses the second
  renderer in `List::set_row_renderer`. Supplying your own row renderer also
  replaces the focus cue.
- Use Composia `93e7dd8` for CMake and vcpkg. If you provide your own SDK,
  update it to that revision, then rebuild the theme and your app.

## 0.1.2 - 2026-12-27

- Keep the viewport focus ring above opaque content when the scrollbar
  is hidden or the content fits. Lists use this ring until a row is current.
- Use Composia `0f6d45e` for CMake and vcpkg. If you provide your own SDK,
  update it to a revision with `ScrollView::set_overlay_renderer`, then rebuild
  the theme and your app.

## 0.1.1 - 2026-12-27

Upgrade from 0.1.0 for fresh installs. Its pinned Composia revision is no longer available.

- Keep idle scrollbars visible when Windows is set to always show them.
- Show keyboard focus on lists and scroll views and size progress rings.
- Improve contrast for plain buttons, switches, glass menus and slider thumbs.
- Use Composia 21fb0ca for source builds and vcpkg. Build the overlay from its checkout.
- Allow `Theme::apply` to style child windows.

## 0.1.0 - 2026-12-26

- Add the `Composia::LiquidGlass` theme with hybrid, frosted, clear, liquid
  and opaque materials.
- Style Composia controls, including draggable switches and menus. Use
  opaque controls when Windows disables transparency or enables high contrast.
- Include the Vista gallery and vcpkg overlays for the theme and Composia.
