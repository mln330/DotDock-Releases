local d = wisp.device.info()
local s = d.safe_area
local function screen(children)
  children.pad = {s.y1+16,d.width-1-s.x2+16,d.height-1-s.y2+16,s.x1+16}
  children.gap = 16
  return ui.screen(children)
end
local progress = state(42)
local function advance() progress:set(math.min(100,progress:get()+10)) end
wisp.tools.register("status", function(_) return {synthetic=true, job="Sample bracket", percent=progress:get(), printer_connected=false} end)
return screen{
 ui.label{text="PRINT DASHBOARD",font=24},
 ui.label{text="SYNTHETIC DEMO",fg="warn"},
 ui.label{text="Sample bracket / PLA",font=20},
 ui.label{text=bind(progress,function(n)return n .. "%" end),font=64},
 ui.label{text="No printer connected",fg="muted"},
 ui.button{ref="advance",text="Advance demo",on_click=advance},
}
