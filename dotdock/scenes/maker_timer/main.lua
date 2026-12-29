local d = wisp.device.info()
local s = d.safe_area
local function screen(children)
  children.pad = {s.y1+16,d.width-1-s.x2+16,d.height-1-s.y2+16,s.x1+16}
  children.gap = 16
  return ui.screen(children)
end
local left = state(30)
local running = state(false)
local deadline = nil
local function start(seconds)
 if type(seconds)~="number" or seconds<1 or seconds>86400 or seconds%1~=0 then return {error="seconds_1_to_86400"} end
 local t=wisp.device.info().time
 if not t then return {error="clock_unavailable_connect_wifi"} end
 left:set(seconds);deadline=t+seconds;running:set(true)
 return {seconds=seconds,started=true}
end
wisp.tools.register("start",function(a)return start(a.seconds)end)
wisp.timer.every(250,function()
 if not running:get() then return end
 local t=wisp.device.info().time
 if not t then return end
 left:set(math.max(0,deadline-t))
 if left:get()==0 then
  running:set(false)
  wisp.notify{title="Workshop",body="Maker timer finished",sound="alarm",wake=true,id="maker_timer"}
 end
end)
return screen{
 ui.label{text="MAKER TIMER",font=26},
 ui.label{text=bind(left,function(n)return string.format("%02d:%02d",n//60,n%60)end),font=64},
 ui.label{text=bind(running,function(v)return v and "Running" or "Ready" end)},
 ui.button{ref="start",text="Start 30 seconds",on_click=function()start(30)end},
 ui.button{ref="stop",text="Stop",on_click=function()running:set(false)end},
 ui.label{text="Reminder only; no machine control",font=16},
}
