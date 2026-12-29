// Portrait remix of SaltyAce 3.5 Hosyond case (CC BY-NC-SA 4.0).
// Original four mounting bosses and interface flange retained. Rear shell opens behind PCB.
// Portrait bottom y=-52.25. 60 degree face angle. USB-C clearance is dependent on actual board.
$fn=36;
module rounded_rect(w,h,r) { offset(r=r) square([w-2*r,h-2*r],center=true); }
module yz_wedge(poly,width) {
    // 2D (y,z) -> 3D (x,y,z)
    multmatrix([[0,0,1,0],[1,0,0,0],[0,1,0,0],[0,0,0,1]])
       linear_extrude(height=width,center=true) polygon(poly);
}
module outer() {
    intersection() {
        yz_wedge([[-52.25,5.1],[52.25,5.1],[52.25,15],[-26.27,58],[-52.25,13]],60);
        translate([0,0,4.9]) linear_extrude(55) rounded_rect(58.5,104.5,3.5);
    }
}
module inner() {
    // Invades front opening deliberately; 2.4mm shell walls, no solid behind display.
    intersection() {
        yz_wedge([[-50,-1],[50,-1],[50,13.2],[-25.6,55.2],[-50,12.2]],54.0);
        translate([0,0,-2]) linear_extrude(60) rounded_rect(53.6,100,1.8);
    }
}
module rim() {
    intersection() {
      import("assembly_2.stl",convexity=8);
      translate([-31,-54,-1]) cube([62,108,6.85]);
    }
}
module rear() {
    difference(){
      union() {
        rim();
        difference(){ outer(); inner(); }
      }
      // Side ventilation and audio outlet, away from front mounting bosses.
      for (i=[-2:2]) translate([-35,-12+i*5,24]) rotate([0,90,0]) cylinder(h=70,r=1.5);
      // Keep the lower short edge open around the port; support at right/left.
      translate([-13,-55,-1]) cube([26,11,16]);
      // Same on top so case can be evaluated in either native orientation.
      translate([-13,44,-1]) cube([26,11,17]);
    }
}
