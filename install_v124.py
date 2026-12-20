"""Install/repair Boxplorer2 OpenXR V1.06 from a expanded source tree."""
from pathlib import Path
import configparser, hashlib, shutil, tempfile, sys
from datetime import datetime
HERE=Path(__file__).resolve().parent
EXPECTED_SHADER_COUNT=165

def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024),b''): h.update(chunk)
    return h.hexdigest()

def check_tree(tree, manifest, allow_library_changes=False):
    problems=[]
    for name,expected in manifest.items():
        if allow_library_changes and name.startswith('library/'): continue
        p=tree/name
        if not p.is_file(): problems.append('missing: '+name)
        elif digest(p)!=expected: problems.append('different: '+name)
    return problems

def install(root):
    root.mkdir(parents=True,exist_ok=True)
    source=HERE/'source'
    if not (source/'CMakeLists.txt').is_file(): raise ValueError('Missing source directory')
    if root.resolve().is_relative_to(source.resolve()) or source.resolve().is_relative_to(root.resolve()):
        raise ValueError('Use a separate build workspace outside the repository')
    target=root/'source'
    with tempfile.TemporaryDirectory(prefix='v106_repair_',dir=root) as temp:
        stage=Path(temp)/'source'
        manifest={p.relative_to(source).as_posix():digest(p) for p in source.rglob('*') if p.is_file()}
        shutil.copytree(source,stage)
        missing=check_tree(stage,manifest)
        if missing: raise ValueError('Payload integrity failure: '+', '.join(missing))
        shader_count=sum(p.suffix in ('.vert','.frag','.comp') for p in (stage/'shaders').iterdir() if p.is_file())
        if shader_count!=EXPECTED_SHADER_COUNT: raise ValueError(f'Expected 165 shader files, found {shader_count}')
        print(f'Source copy OK: {len(manifest)} files, {shader_count} shaders')
        problems=check_tree(target,manifest,allow_library_changes=True) if target.exists() else ['new installation']
        if target.exists() and not problems:
            print('Existing V1.06 sources verified:',target)
        else:
            print('Source repair required: '+ '; '.join(problems[:12]))
            if len(problems)>12: print(f'... {len(problems)-12} additional mismatches')
            previous=target/'library'
            if previous.is_dir(): shutil.copytree(previous,stage/'library',dirs_exist_ok=True)
            backup=None
            if target.exists():
                backup=root/(target.name+'_backup_'+datetime.now().strftime('%Y%m%d_%H%M%S_%f'))
                target.rename(backup)
                print('Previous source tree backed up:',backup)
            try:
                stage.rename(target)
                problems=check_tree(target,manifest,allow_library_changes=True)
                if problems: raise ValueError('Installed source verification failed: '+', '.join(problems))
            except BaseException:
                if target.exists(): target.rename(Path(temp)/'failed_source')
                if backup is not None: backup.rename(target)
                raise
        print('Verified installed source:',target)
        print('scene.h: OK; all engine headers and 165 built-in shaders verified')
    # The release is isolated; never read or write an old installation's settings.
    profiles=root/'shader_profiles'
    dest=root/'boxplorer2_v106.ini'
    if not dest.exists():
        shutil.copyfile(HERE/'boxplorer2_v124_probe.default.ini',dest)
        print('New dedicated V1.06 configuration:',dest)
    else:
        print('Existing V1.06 settings preserved:',dest)
    profiles.mkdir(exist_ok=True)
    for seed in (target/'seed_profiles').iterdir():
        if not seed.is_dir(): continue
        local=profiles/seed.name
        if not local.exists(): shutil.copytree(seed,local); continue
        if (seed/'settings.ini').is_file() and not (local/'settings.ini').exists():
            shutil.copyfile(seed/'settings.ini',local/'settings.ini')
        # Never restore missing local start-state files on an existing profile.
    # Migrate retired public methods in the global INI too.
    cfg=configparser.ConfigParser(interpolation=None,strict=False);cfg.read(dest,encoding='utf-8-sig')
    changed=False
    for sec in cfg.sections():
        for k in ('sharpness','taa_sharpness'):
            if cfg.remove_option(sec,k):changed=True
    for g in ('graphics','graphics.reflectoids'):
        if not cfg.has_section(g):continue
        if cfg.get(g,'upscaler',fallback='0') in ('1','2'):cfg.set(g,'upscaler','0');changed=True
        for k in ('taa','center_taa'):
            if cfg.get(g,k,fallback='0')!='0':cfg.set(g,k,'0');changed=True
    if changed:
        with dest.open('w',encoding='utf-8') as f:cfg.write(f,space_around_delimiters=False)


if __name__=='__main__':
    if len(sys.argv)!=2: sys.exit("Use BUILD_RELEASE.bat or provide a separate temporary workspace.")
    try: install(Path(sys.argv[1]))
    except (OSError,ValueError) as e: print('ERROR:',e,file=sys.stderr);sys.exit(1)
