--!nonstrict
-- Left and right click open the Shaula menu, as in the Noctalia 4 widget.

barWidget.setGlyph("camera")
barWidget.setTooltip("Shaula screenshots")

local function toggleMenu()
  noctalia.togglePanel("fgonzalezurriola/shaula:menu")
end

function onClick()
  toggleMenu()
end

function onRightClick()
  toggleMenu()
end
