<?php
// Seitencheck: ruft alle Seiten (öffentlich, Konto, Admin) ab und meldet HTTP-Fehler und PHP-Warnungen.
// Aufruf: php tools/dev/pages-check.php   (Dev-Server muss auf 127.0.0.1:8080 laufen, vorher tools/dev/reset.php)
// Sprache: PAGES_LANG=fr php tools/dev/pages-check.php
require dirname(__DIR__, 2) . '/app/bootstrap.php';
use App\Core\Db;
$host = 'http://127.0.0.1:8080';
$bad = 0; $n = 0; $t0 = microtime(true); $sizes = [];
$get = function (string $p, array $cookies = []) use ($host, &$bad, &$n, &$sizes) {
    $h = ['Accept: text/html'];
    if (getenv('PAGES_LANG')) $cookies['lang'] = getenv('PAGES_LANG'); // z. B. PAGES_LANG=fr (mit JSAPI_TX_COLLECT=1 am Server: fehlende Übersetzungen sammeln)
    if ($cookies) $h[] = 'Cookie: ' . implode('; ', array_map(fn($k, $v) => "$k=$v", array_keys($cookies), $cookies));
    $b = (string)file_get_contents($host . $p, false, stream_context_create(['http' => ['ignore_errors' => true, 'follow_location' => 0, 'header' => implode("\r\n", $h)]]));
    $n++;
    $sizes[$p] = strlen($b);
    // PAGES_GREP='/muster/i': Seiten melden, deren sichtbarer Text das Muster enthält
    if (($g = getenv('PAGES_GREP')) && preg_match($g, strip_tags(preg_replace('#<script.*?</script>#s', '', $b)), $gm)) echo "GREP $p: {$gm[0]}\n";
    preg_match('#HTTP/\S+ (\d+)#', $http_response_header[0], $m);
    if ((int)$m[1] !== 200 || preg_match('/(Warning|Notice|Deprecated|Fatal error)<\/b>:|Uncaught|internal_error/i', $b)) {
        $bad++;
        echo "BAD $p [{$m[1]}] " . substr(strip_tags(preg_replace('/\s+/', ' ', $b)), 0, 300) . "\n";
    }
    return $b;
};
foreach (array_keys(App\Modules\Registry::all()) as $k) $get('/modules/' . $k);
if (!App\Core\Extensions::off('integrations')) { // Selbst bauen: Übersicht, Boards, Module
    $get('/build');
    foreach (App\Diy\Boards::all() as $k => $b) if (($b['status'] ?? '') !== 'none') $get('/build/board/' . $k);
    foreach (array_keys(App\Diy\Catalog::all()) as $k) $get('/build/' . $k);
}
foreach (['/', '/modules', '/modules?cat=automation', '/modules?q=temperatur', '/modules?q=zzzz', '/docs', '/playground', '/playground?module=parking-quota', '/pricing', '/imprint', '/privacy', '/login', '/register'] as $p) $get($p);
// eingeloggt als Superadmin
$sa = Db::one("SELECT * FROM users WHERE role='superadmin' ORDER BY id LIMIT 1");
$c = [];
$html = (string)file_get_contents("$host/login", false, stream_context_create(['http' => ['ignore_errors' => true]]));
foreach ($http_response_header as $l) if (preg_match('/^Set-Cookie:\s*([^=]+)=([^;]*)/i', $l, $mm)) $c[$mm[1]] = $mm[2];
preg_match('/name="_csrf" value="([^"]+)"/', $html, $m);
file_get_contents("$host/login", false, stream_context_create(['http' => ['method' => 'POST', 'ignore_errors' => true, 'follow_location' => 0,
    'header' => "Content-Type: application/x-www-form-urlencoded\r\nCookie: " . implode('; ', array_map(fn($k, $v) => "$k=$v", array_keys($c), $c)),
    'content' => http_build_query(['_csrf' => $m[1], 'email' => $sa['email'], 'password' => getenv('DEV_ADMIN_PASS') ?: 'passwort123'])]]));
foreach ($http_response_header as $l) if (preg_match('/^Set-Cookie:\s*([^=]+)=([^;]*)/i', $l, $mm)) $c[$mm[1]] = $mm[2];
foreach (['/account', '/account/instances', '/account/keys', '/account/credits', '/account/profile', '/account/security', '/account/automations', '/account/notifications', '/account/subscriptions',
          '/account/devices', '/account/devices/add', '/account/integrations', '/account/monitors', '/account/status', '/account/dashboards', '/account/mail', '/account/mail-templates',
          '/account/team', '/account/sso', '/account/log', '/account/support', '/account/orders', '/account/assistant', '/account/ai-rights', '/account/ai-changes',
          '/admin', '/admin/users', '/admin/modules', '/admin/modules?cat=automation', '/admin/modules?q=log', '/admin/modules?f=off', '/admin/orders', '/admin/packages', '/admin/settings', '/admin/instances'] as $p) $get($p, $c);
// Instanzseiten aller Typen eines Testnutzers
$u1 = Db::val("SELECT id FROM users WHERE email='u1@autotest.local'");
Db::update('users', ['password_hash' => password_hash('passwort123', PASSWORD_DEFAULT)], 'id=?', [$u1]);
foreach (Db::all('SELECT uuid FROM instances WHERE user_id IN (?, ?) LIMIT 60', [$u1, $sa['id']]) as $r) { $get('/i/' . $r['uuid'], $c); $get('/d/' . $r['uuid'], $c); }
arsort($sizes);
printf("%d Seiten, %d fehlerhaft, %.1f s. Größte: %s\n", $n, $bad, microtime(true) - $t0, json_encode(array_map(fn($s) => round($s / 1024) . ' KB', array_slice($sizes, 0, 5))));
