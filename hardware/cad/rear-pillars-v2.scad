use <rear-split-base.scad>
use <split-base.scad>
$fn=56;
alpha=atan2(43,78.52);off=38.253296221;
module continuous_corner_posts(){
 intersection(){
  outer();
  union()for(x=[-23.35,24.55],y=[-47.25,47.25]){
   translate([x,y,5.78]) difference(){
    union(){
     cylinder(h=4.25,r1=3.65,r2=2.8);
     translate([0,0,4.15])cylinder(h=55,r=2.8);
    }
    // The actual front collar projects into this space through assembly z=6.2.
    // Leave radius 2.90 clear until z=6.28, then taper the screw channel.
    union(){
      translate([0,0,-.1])cylinder(h=.60,r=2.90);
      translate([0,0,.49])cylinder(h=1.25,r1=2.90,r2=1.95);
      translate([0,0,1.73])cylinder(h=60,r=1.95);
    }
   }
  }
 }
}
translate([0,0,off])rotate([180+alpha,0,0])
union(){symmetric_rear();continuous_corner_posts();}
