/* Shared component installer for the OS/2 binary distribution. */
call RxFuncAdd 'SysLoadFuncs', 'RexxUtil', 'SysLoadFuncs'
call SysLoadFuncs
parse upper arg action component priority
if priority <> '' & (action <> 'INSTALL' | component <> 'IFI' | priority <> 'FIRST') then exit 1
if action <> 'INSTALL' & action <> 'REMOVE' then exit 1
parse source . . script
package = left(script,lastpos('\',script))
parse value value('SYSTEM_INI',,'OS2ENVIRONMENT') with drive ':' .
if length(drive) <> 1 then exit 1
if component = 'HOOK' then do
  dll = 'efontsm.dll'
  app = 'PM_ED_HOOKS'
  key = 'MODULENAME'
  registration = 'EFONTSM'
end
else if component = 'IFI' then do
  dll = 'efontifi.dll'
  app = 'PM_Font_Drivers'
  key = 'EFONTIFI'
  registration = translate(drive || ':\OS2\DLL\' || dll)
end
else exit 1
target = drive || ':\OS2\DLL\' || dll
source = package || dll
if stream(source,'c','query exists') = '' then source = package || 'dist\' || dll
current = SysIni('USER',app,key)
if current = 'ERROR:' then current = ''
current = translate(strip(current,'T','00'x))
exists = stream(target,'c','query exists') <> ''
/* A pending rotation can be resumed even if a driver key was between writes. */
if component = 'IFI' then do
  if SysIni('USER','eFontSmooth.Setup','DriverOrder') <> 'ERROR:' then do
    if rotateDrivers() <> 0 then return 1
  end
end
if action = 'REMOVE' then do
  if current <> '' & current <> registration then do
    say 'Leaving the existing registration for' key 'in place.'
    return 0
  end
  if exists then if sameFile(source,target) <> 1 then do
    say 'File differs from this package or is unreadable. Keeping' target
    return 1
  end
  if current <> '' then if SysIni('USER',app,key,'DELETE:') <> '' then return 1
  if exists then if SysFileDelete(target) <> 0 then do
    say target 'is still in use. Restart and run UNINSTALL.CMD again.'
    return 0
  end
  say component 'removed or already absent.'
  return 0
end
if current <> '' & current <> registration then do
  say 'Another module is registered under' app '/' key
  return 1
end
if exists then do
  if sameFile(source,target) = 1 & current = registration then do
    if component = 'IFI' then return preferDriver()
    say component 'already installed.'
    return 0
  end
  say 'Keeping existing file' target
  return 1
end
if left(stream(source,'c','open read'),6) <> 'READY:' then do
  say 'Cannot read' source
  return 1
end
if left(stream(target,'c','open write'),6) <> 'READY:' then do
  call stream source,'c','close'
  return 1
end
failed = 0
do while chars(source) > 0
  block = charin(source,,65536)
  if length(block) = 0 then do
    failed = 1
    leave
  end
  if charout(target,block) <> 0 then do
    failed = 1
    leave
  end
end
call stream source,'c','close'
closed = stream(target,'c','close')
if failed | left(closed,6) <> 'READY:' | sameFile(source,target) <> 1 then do
  call SysFileDelete target
  say 'Copy failed for' target
  return 1
end
if SysIni('USER',app,key,registration || '00'x) <> '' then do
  call SysFileDelete target
  say 'Cannot write registration for' component
  return 1
end
if component = 'IFI' then return preferDriver()
say component 'installed. Restart OS/2 to activate.'
return 0

/* PM tries drivers in profile order. Preserve the byte values and relative
   order of the other registrations. Rotate one key at a time. */
preferDriver: procedure
app = 'PM_Font_Drivers'
if SysIni('USER',app,'ALL:','keys.') <> '' then return 1
if translate(keys.1) = 'EFONTIFI' then do
  say 'EFONTIFI is first. Restart OS/2 to activate.'
  return 0
end
plan = ''
do i = 1 to keys.0
  k = keys.i
  if translate(k) = 'EFONTIFI' then iterate
  v = SysIni('USER',app,k)
  if v = 'ERROR:' then return 1
  plan = plan c2x(k) || ':' || c2x(v)
end
if SysIni('USER','eFontSmooth.Setup','DriverOrder',strip(plan)) <> '' then return 1
return rotateDrivers()

rotateDrivers: procedure
app = 'PM_Font_Drivers'
plan = SysIni('USER','eFontSmooth.Setup','DriverOrder')
if plan = 'ERROR:' then return 1
do i = 1 to words(plan)
  record = word(plan,i)
  parse var record keyHex ':' valueHex
  k = x2c(keyHex)
  v = SysIni('USER',app,k)
  if v = 'ERROR:' then v = x2c(valueHex)
  else do
    if SysIni('USER',app,k,'DELETE:') <> '' then signal orderFailed
  end
  if SysIni('USER',app,k,v) <> '' then signal orderFailed
end
if SysIni('USER','eFontSmooth.Setup','DriverOrder','DELETE:') <> '' then signal orderFailed
say 'EFONTIFI is first. Restart OS/2 to activate.'
return 0
orderFailed:
say 'Could not finish the driver order. Run INSTALL.CMD IFI again to resume.'
return 1

sameFile: procedure
parse arg a,b
size = stream(a,'c','query size')
if size = '' | size <> stream(b,'c','query size') then return 0
if left(stream(a,'c','open read'),6) <> 'READY:' then return 0
if left(stream(b,'c','open read'),6) <> 'READY:' then do
  call stream a,'c','close'
  return 0
end
same = 1
do offset = 1 to size by 65536
  n = min(65536,size-offset+1)
  leftBlock = charin(a,,n)
  if length(leftBlock) <> n | leftBlock \== charin(b,,n) then do
    same = 0
    leave
  end
end
call stream a,'c','close'
call stream b,'c','close'
return same
