"""Produce provisional batch layouts, without installing or exporting to NIF."""
import concurrent.futures, traceback
import living_rig as build

def run(job):
    try:
        build.build(job,build.group(job))
    except (Exception,SystemExit):
        traceback.print_exc()
        return job

if __name__=='__main__':
    order=['scSpaceMantaGuardian','scSpaceWhale','scVoidShark','scFaunaSentinel','scFaunaResearch']
    jobs=order+[j for j in build.SPEC if build.group(j)>=4 and j not in order]
    with concurrent.futures.ProcessPoolExecutor(3) as pool:
        failures=list(filter(None,pool.map(run,jobs)))
    if failures: raise SystemExit(str(failures))

