"""Orient the finished mechanical body toward Starfield actor +Y, below the motion root."""
from pathlib import Path
import numpy as np


def face_forward(rig: Path, api):
    from _robo_kitten_walk import rig_frames, quaternion
    names, parents, local, world = rig_frames(api, rig)
    body = names.index("COM")
    head = names.index("Head")
    if world[head][1, 3] > world[body][1, 3]:
        return
    source = api._LoadSFBGSSkeletonRigFromFileC(str(rig), False)
    dest = api._CreateSkeletonRigC(api._GetSkeletonRigNameC(source))
    msg = api._CreateStringContainerC()
    api._SFBGSRigPackage_AddPackageToSkeletonRigC(dest, msg, True)
    yaw = np.diag([-1., -1., 1., 1.])
    for i, name in enumerate(names):
        transform = local[i]
        if i == body:
            parent = world[parents[i]]
            transform = np.linalg.inv(parent) @ yaw @ world[i]
        q = quaternion(transform[:3, :3])
        name = name.encode()
        api._AddBoneToSkeletonRigC(dest, *q, *transform[:3, 3], name, parents[i], True, msg)
        old = api._GetSkeletonBoneC(source, i, False)
        new = api._GetSkeletonBoneC(dest, i, False)
        kind = api._GetBoneTypeC(old)
        api._SetBoneTypeC(new, kind)
        api._SetMirrorIndexC(new, api._GetMirrorIndexC(old))
        if api._GetBoneTypeAsStringC(old).lower() == b"twist":
            api._SetTwistBonePropertiesC(new, True, api._GetTwistBoneDriverIndexC(old, False),
                                         api._GetTwistBoneDriverWeightC(old, False), msg)
        key = api._SFBGSRigPackage_GetBoneKeyC(source, name)
        if key != 255:
            assert api._SFBGSRigPackage_AddBoneNameToMapC(dest, key, name, msg, False)
    api._SFBGSRigPackage_SetMannequinC(dest, bool(api._SFBGSRigPackage_IsMannequinC(source)))
    precision = api._SFBGSRigPackage_GetPrecisionTypeC(source)
    if precision:
        api._SFBGSRigPackage_SetPrecisionToCustomC(dest, api._SFBGSRigPackage_GetHighPrecisionValueC(source),
                                                    api._SFBGSRigPackage_GetLowPrecisionValueC(source))
    out = rig.with_suffix(".forward.rig")
    if not api._SaveSkeletonRigToSFBGSFormatDirectC(dest, str(out), msg):
        raise ValueError("Kitten rig export failed")
    after, links, _, posed = rig_frames(api, out)
    assert after == names and links == parents
    for i in range(len(names)):
        j = i
        while j >= 0 and j != body:
            j = parents[j]
        assert np.allclose(posed[i], yaw @ world[i] if j == body else world[i], atol=1e-5), names[i]
    out.replace(rig)
