use <rear-split-base.scad>
module symmetric_rear(){
difference(){
 rear();
 translate([-26.75,-44.0,5.02])cube([7.0,88.0,.90]);
}}
