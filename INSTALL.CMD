/* eFontSmooth 0.1 beta - install one component. */
parse upper arg option
if option = '' then option = 'HOOK'
if option <> 'HOOK' & option <> 'IFI' then do
  say 'Usage: INSTALL.CMD [IFI]'
  exit 1
end
parse source . . script
helper = left(script,lastpos('\',script)) || 'EFSSETUP.CMD'
'call "' || helper || '" INSTALL' option
exit rc
