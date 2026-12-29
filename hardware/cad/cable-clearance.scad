// USB-C per LCDWiki ES3C35P outline: centered on short edge.
// Cut both orientations so native portrait rotation can be chosen on first fit.
// 21 mm wide x 10.7 mm from the face lip to the rear opening; no screw or LCD area is crossed.
module usb_clearance() {
 for (sign=[-1,1]) scale([1,sign,1]) translate([-10.5,44.5,3.25]) cube([21,12.5,12]);
}
