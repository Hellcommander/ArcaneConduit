"""Whip poses in lead-hand coordinates. Phase 1 is the catalog contact frame."""
from scipy.interpolate import PchipInterpolator

# Phase, wrist xyz (cm), torso yaw, forearm roll, wrist flexion, weight shift (cm).
# Each attack returns to the same one-handed ready pose on either lead.
ready=(20,30,126,9,14,0,0)
keys={
    'whip_cut': [ # shoulder-height chamber into a short diagonal draw
        (.35,34,22,143,-7,4,11,-2),
        (.78,26,43,142,14,22,9,2),
        (1,5,52,126,27,45,-7,4),
        (1.22,-10,45,113,35,56,-16,4),
        (1.43,-4,35,108,26,42,-8,2),
        (1.67,12,31,113,16,27,0,0)],
    'whip_slash': [ # low cross-body load, then an ascending backhand
        (.43,-7,33,106,29,63,-11,-2),
        (.74,-3,43,114,23,52,-8,2),
        (.90,8,52,127,17,34,0,5),
        (1,18,55,139,12,17,11,6),
        (1.26,42,39,153,-9,-9,18,4),
        (1.48,47,30,145,-10,-4,7,1),
        (1.68,39,23,132,-4,6,0,-1)],
    'whip_crack': [ # high elbow, snap the wrist late, recoil along the line
        (.39,32,17,155,-5,-6,18,-2),
        (.66,27,28,167,7,-10,23,1),
        (.87,16,50,157,21,9,15,6),
        (1,8,61,139,25,28,-14,8),
        (1.14,6,56,125,28,44,-22,7),
        (1.36,13,45,128,22,36,-8,5),
        (1.57,21,40,139,16,14,8,2)],
    'whip_wave': [ # broad level sweep driven by the waist
        (.32,44,18,122,-11,9,0,-3),
        (.58,54,31,119,-14,16,13,-2),
        (.82,37,51,120,10,34,11,3),
        (1,3,58,123,25,55,0,6),
        (1.29,-22,38,130,44,70,-9,4),
        (1.58,-5,31,139,31,48,-4,1)],
    'whip_hook': [ # dip, rising catch and sharp elbow pull
        (.38,34,23,102,-3,29,-11,-3),
        (.72,29,45,114,10,15,-8,2),
        (.90,20,54,138,19,-5,6,5),
        (1,14,51,154,22,-19,17,5),
        (1.28,12,43,158,24,-24,22,3),
        (1.49,24,25,137,6,-8,-6,-2),
        (1.68,30,21,124,1,5,-9,-3)],
    'whip_reap': [ # reverse torso and palm at the second live window
        (.30,37,20,146,-7,-3,12,-3),
        (.62,54,26,144,-19,12,18,-3),
        (1,1,57,119,32,54,-7,8),
        (1.23,-22,38,113,46,68,-18,6),
        (1.34,-19,36,118,39,55,-9,4),
        (1.46,-6,45,126,26,26,2,3),
        (1.56,12,50,133,12,5,11,1),
        (1.75,44,24,132,-12,-9,15,-4),
        (1.89,32,20,123,1,4,4,-2)]
}
def curve(rows):
    # Level tangents at both ends prevent a wrist jerk on a queued follow-up.
    knots=[(-.1,*ready),(0,*ready),*rows,(2,*ready),(2.1,*ready)]
    return PchipInterpolator([x[0] for x in knots],[x[1:] for x in knots])

paths={name:curve(rows) for name,rows in keys.items()}

def sample(name,t,first):
    p=paths[name](max(0,min(2,t)))
    if first:
        # Keep the winding arm outside the central sight line, with reduced
        # camera-side travel. The center of the strike stays on the same frame.
        p[0]=20+(p[0]-20)*.84
        p[2]=126+(p[2]-126)*.83
        p[3]=9+(p[3]-9)*.69
        p[6]*=.38
    return p
