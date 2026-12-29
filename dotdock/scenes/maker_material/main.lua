local d = wisp.device.info()
local s = d.safe_area
local function screen(children)
  children.pad = {s.y1+16,d.width-1-s.x2+16,d.height-1-s.y2+16,s.x1+16}
  children.gap = 16
  return ui.screen(children)
end
local grams = state(100)
local result = state("PLA: 100 g = $2.00")
local function calc(g,c)
 if type(g)~="number" or type(c)~="number" or g<0 or g>100000 or c<0 or c>10000 then return {error="invalid_range"} end
 local cost=g*c/1000
 result:set(string.format("%.0f g = $%.2f",g,cost))
 return {grams=g,price_per_kg=c,cost=cost}
end
wisp.tools.register("cost",function(a)return calc(a.grams,a.price_per_kg)end)
wisp.tools.register("convert",function(a)
 if type(a.mm)~="number" or math.abs(a.mm)>1000000 then return {error="invalid_range"} end
 return {mm=a.mm,inches=a.mm/25.4}
end)
return screen{
 ui.label{text="MATERIAL CALCULATOR",font=22},
 ui.label{text="PLA at $20 per kg",fg="muted"},
 ui.label{text=result,font=26},
 ui.button{ref="add",text="Add 25 g",on_click=function()grams:set(grams:get()+25);calc(grams:get(),20)end},
 ui.button{ref="reset",text="Reset",on_click=function()grams:set(100);calc(100,20)end},
 ui.label{text="Ask: cost of 235 g at $24/kg",font=16},
}
