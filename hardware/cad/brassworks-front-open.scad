// DotDock Brassworks / Instrument Edition. SaltyAce portrait case remix, CC BY-NC-SA 4.0.
use <cable-clearance.scad>
$fn=56;
module rail_outline(inset=0){polygon([[28.15,-43],[29.25,-43],[32.3-inset,-36],[32.3-inset,36],[29.25,43],[28.15,43]]);}
module line_relief(w,h,depth=.63){linear_extrude(height=depth)offset(r=.3)square([w-.6,h-.6],center=true);}
module rail(){difference(){hull(){linear_extrude(height=.12)rail_outline(0);translate([0,0,4.3])linear_extrude(height=.12)rail_outline(1.0);}
 // Long pinstripe bounded by 5 little diagonal knurled cuts at each end.
 translate([30.8,0,-.02])linear_extrude(height=.52)hull(){translate([0,-22])circle(r=.54);translate([0,22])circle(r=.54);}
 for(sign=[-1,1],i=[0:3])translate([30.85,sign*(25.2+i*2.45),-.02])rotate([0,0,sign*27])line_relief(.95,2.15,.56);
}}
module annulus(ro,ri,depth=.52){difference(){cylinder(r=ro,h=depth);translate([0,0,-.1])cylinder(r=ri,h=depth+.2);}}
module engraving(){
 // Face-only nameplate, serial detail and skirt stripes. Letter edges >= nozzle scale.
 translate([0,-43.55,-.02])mirror([1,0,0])linear_extrude(height=.63)text("DOTDOCK",size=3.9,font="Liberation Sans:style=Bold",halign="center",valign="center",spacing=1.08);
 translate([0,-49,-.02])mirror([1,0,0])linear_extrude(height=.46)text("01",size=2.7,font="Liberation Sans:style=Bold",halign="center",valign="center");
 for(sign=[-1,1])translate([sign*8.8,-49,-.02])line_relief(10,.78,.50);
 // Art Deco instrument emblem, no pretend electronics. Center diamond with circular halo and graduated wings.
 translate([0,44.7,-.02])annulus(2.8,1.92,.58);
 translate([0,44.7,-.02])rotate([0,0,45])linear_extrude(height=.57)square([1.55,1.55],center=true);
 for(sign=[-1,1],i=[0:2])translate([sign*(8.6+i*.55),43.35+i*1.39,-.02])line_relief(6+i*1.8,.79,.58);
 // Four outer-face collars. Real screw hole and countersink not enlarged; shallow outside relief only.
 for(x=[-23.35,24.55],y=[-47.25,47.25])translate([x,y,-.02])annulus(4.0,3.18,.45);
}
// Drill through the original 1.2 mm cap and internal modeled threads, not just decorative relief.
module screw_passages(){for(x=[-23.35,24.55],y=[-47.25,47.25]) translate([x,y,-.25]) cylinder(h=14,r=1.80,$fn=96);}
difference(){union(){import("original-front.stl",convexity=12);for(sign=[-1,1])scale([sign,1,1])rail();}usb_clearance();engraving();screw_passages();translate([27.90,-0.35,9.8])cube([4.2,15.25,4.2]);}
