/* eFontSmooth 0.1 beta - remove both components, including deferred files. */
parse upper arg option
if option <> '' then do
  say 'Usage: UNINSTALL.CMD'
  exit 1
end
parse source . . script
helper = left(script,lastpos('\',script)) || 'EFSSETUP.CMD'
'call "' || helper || '" REMOVE IFI'
firstRC = rc
'call "' || helper || '" REMOVE HOOK'
exit max(firstRC,rc)
