# analyze-nettrace.ps1 - one-shot verdict analyzer for a NET_TRACE run log
# Implements the section-100 checklist (domain=10 3-step verdict) plus the
# section-103 section-1 discriminator table (sendto payload-head transitions
# are the primary signal; recv=0 is NOT evidence of no reads).
#
# Usage:  powershell -File analyze-nettrace.ps1 <path\to\nettrace.log>
# Output: ASCII only (console is CP932). Exit code 0 always (report tool).

param(
    [Parameter(Mandatory = $true)][string]$Path
)

if (-not (Test-Path $Path)) { Write-Host "NOT FOUND: $Path"; exit 0 }
$lines = [IO.File]::ReadAllLines($Path)
Write-Host ("== analyze-nettrace: {0} ({1} lines) ==" -f $Path, $lines.Count)

# --- 1. domain=10 three-step verdict (section-100 checklist item 1) --------
$s10ok   = @($lines | Select-String -SimpleMatch 'socket(domain=10').Count
$s10fail = @($lines | Select-String 'socket\(domain=10[^\r\n]*FAILED err=(\d+)').Count
$e10047  = @($lines | Select-String -SimpleMatch 'err=10047').Count
$anyFail = @($lines | Select-String '\) FAILED err=').Count
Write-Host ("[1] domain=10 attempts={0}  failed={1}  err=10047 lines={2}  all-FAILED-lines={3}" -f $s10ok, $s10fail, $e10047, $anyFail)
if ($s10ok -eq 0) {
    Write-Host "    VERDICT STEP-A: NOT VERIFIED (0 attempts - trace cannot judge; menu-stuck run?)"
} elseif ($e10047 -gt 0) {
    Write-Host "    VERDICT STEP-B: FAIL (err=10047 reappeared - AF_INET6 translation regressed)"
} else {
    Write-Host "    VERDICT STEP-B/C: PASS (no err=10047; translated path in effect)"
}

# --- 2. sendto payload heads (section-103 primary discriminator) -----------
$heads = @{}
foreach ($m in ($lines | Select-String 'sendto\(fd=\d+\) -> (-?\d+).*? head=([0-9a-f]*)')) {
    $res = $m.Matches[0].Groups[1].Value
    $h = $m.Matches[0].Groups[2].Value
    if ($h.Length -ge 4) { $k = $h.Substring(0, 4) } else { $k = $h }
    if (-not $heads.ContainsKey($k)) { $heads[$k] = [pscustomobject]@{ n = 0; sent = 0; err = 0 } }
    $heads[$k].n++
    if ($res -ge 0) { $heads[$k].sent++ } else { $heads[$k].err++ }
}
Write-Host ("[2] sendto head prefixes (2-byte, count / ok / err):")
foreach ($k in ($heads.Keys | Sort-Object)) {
    $o = $heads[$k]
    $meaning = ''
    if ($k -eq 'ffff') { $meaning = ' <- 10-byte probe (RakNet offline ping style)' }
    if ($k -eq '16fe') { $meaning = ' <- DTLS handshake (0x16 fe fd = TLS 1.2 record)' }
    if ($k -eq '0001') { $meaning = ' <- STUN Binding Request (magic cookie 2112a442 follows; ICE phase)' }
    Write-Host ("    head={0}  n={1}  ok={2}  err={3}{4}" -f $k, $o.n, $o.sent, $o.err, $meaning)
}

# --- 3. read path (fallback is trace-visible from alpha13; alpha12: only
#        recvfrom/recvmsg lines exist - the read()/read_chk fallback has no
#        trace lines at all, so zero here is NOT proof of zero reads) -------
$rf = @($lines | Select-String 'recvfrom\(fd=\d+\) -> (-?\d+)')
$rm = @($lines | Select-String 'recvmsg\(fd=\d+\) -> (-?\d+)')
$rd = @($lines | Select-String '\bread\(fd=\d+\) -> (-?\d+)')
function SumPositive($arr) { $t = 0; foreach ($m in $arr) { $v = [int]$m.Matches[0].Groups[1].Value; if ($v -gt 0) { $t += $v } }; $t }
function FirstPositive($arr) { foreach ($m in $arr) { $v = [int]$m.Matches[0].Groups[1].Value; if ($v -gt 0) { return $v } }; return $null }
Write-Host ("[3] recvfrom lines={0} (bytes>0 sum={1})  recvmsg lines={2} (bytes>0 sum={3})  read lines={4}" -f $rf.Count, (SumPositive $rf), $rm.Count, (SumPositive $rm), $rd.Count)
$fp = FirstPositive ($rm + $rf + $rd)
if ($null -ne $fp) { Write-Host ("    first positive read = {0} bytes  (section-100 item 2: recvmsg first-call > 0)" -f $fp) }
else { Write-Host "    NO positive read observed on any traced path" }

# --- 4. connect / local ports ----------------------------------------------
$cn = @($lines | Select-String 'connect\(fd=\d+\) (ok|FAILED) err=(\d+)')
$cnOk = @($cn | Where-Object { $_.Line -match ' ok ' }).Count
Write-Host ("[4] connect lines={0} (ok={1})" -f $cn.Count, $cnOk)
$ports = @{}
foreach ($m in ($lines | Select-String ' local=(\d+)')) { $p = $m.Matches[0].Groups[1].Value; if ($ports.ContainsKey($p)) { $ports[$p]++ } else { $ports[$p] = 1 } }
if ($ports.Count) { Write-Host ("    local ports seen: {0}" -f (($ports.Keys | Sort-Object) -join ', ')) }

# --- 5. epoll usage (section-103: 0 lines pre-sign-in = unused) ------------
$ec = @($lines | Select-String -SimpleMatch '[net-trace] epoll_ctl').Count
$ew = @($lines | Select-String -SimpleMatch '[net-trace] epoll_wait').Count
Write-Host ("[5] epoll_ctl lines={0}  epoll_wait lines={1}  (0 = NetherNet did not use epoll)" -f $ec, $ew)

# --- 6. guest crash markers -------------------------------------------------
$ab = @($lines | Select-String -SimpleMatch 'guest abort').Count
$av = @($lines | Select-String -SimpleMatch 'access violation').Count
Write-Host ("[6] guest abort lines={0}  access violation lines={1}" -f $ab, $av)

# --- 7. first-call + summary lines ------------------------------------------
foreach ($m in ($lines | Select-String -SimpleMatch '[net-trace] first call:')) { Write-Host ("[7] {0}" -f $m.Line.Trim()) }
foreach ($m in ($lines | Select-String 'socket=\d+ \(fail=')) { Write-Host ("[7] SUMMARY: {0}" -f $m.Line.Trim()) }

# --- 8. FAILED error histogram (incl. §110 sockopt per-call lines) ----------
$errs = @{}
foreach ($m in ($lines | Select-String 'FAILED err=(\d+)')) { $e = $m.Matches[0].Groups[1].Value; if ($errs.ContainsKey($e)) { $errs[$e]++ } else { $errs[$e] = 1 } }
$soFail = 0
foreach ($m in ($lines | Select-String 'sockopt\(fd=\d+ level=\d+ opt=\d+\) -> -1 err=(\d+)')) {
    $e = $m.Matches[0].Groups[1].Value
    $soFail++
    if ($errs.ContainsKey($e)) { $errs[$e]++ } else { $errs[$e] = 1 }
}
if ($errs.Count) { Write-Host ("[8] FAILED err histogram (sockopt per-call incl.): {0}" -f (($errs.GetEnumerator() | Sort-Object Value -Descending | ForEach-Object { "err=$($_.Key) x$($_.Value)" }) -join '  ')) }

# --- 9. tail for context ------------------------------------------------------
Write-Host "[9] last 12 lines:"
$lines | Select-Object -Last 12 | ForEach-Object { Write-Host ("    {0}" -f $_.Trim()) }
