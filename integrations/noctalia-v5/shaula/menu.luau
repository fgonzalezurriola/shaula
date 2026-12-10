--!nonstrict
-- Every action calls the Shaula CLI; no screenshot logic runs in Noctalia.

local ACTIONS = {
  { label = "Quick Capture", glyph = "crop", command = "shaula capture quick --json", capture = true },
  { label = "Capture Area", glyph = "scan", command = "shaula capture area --json", capture = true },
  { label = "Capture Fullscreen", glyph = "screen-share", command = "shaula capture fullscreen --json", capture = true },
  { label = "Capture All Screens", glyph = "layout-dashboard", command = "shaula capture all-screens --json", capture = true },
  { label = "Settings", glyph = "settings", command = "shaula settings" },
  { label = "Open Screenshots Folder", glyph = "folder", command = "shaula directory screenshots --open" },
  { label = "Report a Bug", glyph = "bug", command = "xdg-open https://github.com/fgonzalezurriola/shaula/issues" },
}

local function run(action)
  panel.close()
  local command = action.command
  if action.capture then
    -- Let the panel unmap first so it does not show up in the capture.
    command = "sleep 0.2; " .. command
  end
  noctalia.runAsync({ "sh", "-lc", command })
end

local function render()
  local items = {}
  for index, action in ipairs(ACTIONS) do
    if index == 5 then
      table.insert(items, ui.separator({}))
    end
    table.insert(items, ui.button({
      text = action.label,
      glyph = action.glyph,
      variant = "ghost",
      contentAlign = "start",
      onClick = function()
        run(action)
      end,
    }))
  end
  panel.render(ui.column({ gap = 2, padding = 6, align = "stretch" }, items))
end

function onOpen()
  render()
end

render()
