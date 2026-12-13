<?php
declare(strict_types=1);

/**
 * JS-API Sicherheits-Scanner – prüft eine laufende Installation von außen (Black-Box).
 *
 *   php tools/security-scan.php https://api.jsicker.de
 *   php tools/security-scan.php https://api.jsicker.de --key=jsk_… --read-key=jsk_… --foreign-uuid=<UUID eines anderen Kontos>
 *   php tools/security-scan.php http://127.0.0.1:8080 --aggressive --report=bericht.html
 *
 * Optionen
 *   --key=jsk_…          API-Benutzer (Recht „Verwalten“) → prüft Anmeldung, Schlüssel in der URL, MCP, Instanz-Zugriffe
 *   --read-key=jsk_…     API-Benutzer nur „Lesen“ → darf nichts ändern
 *   --foreign-uuid=…     UUID einer Instanz eines ANDEREN Kontos → darf mit --key nicht lesbar sein (IDOR)
 *   --aggressive         zusätzlich Drossel-Tests (Login, API) – kann die eigene IP kurz sperren
 *   --report=datei.html  Bericht als HTML (sonst nur Konsole); .json für maschinenlesbar
 *   --insecure           TLS-Zertifikat nicht prüfen (nur für lokale Tests)
 *
 * Grundsatz: nur lesende bzw. harmlose Anfragen. Nichts wird gelöscht; mit --key wird höchstens eine
 * Test-Instanz angelegt und am Ende wieder gelöscht. Nur gegen eigene Installationen verwenden.
 */

if (PHP_SAPI !== 'cli') {
    http_response_code(404);
    exit;
}
if (!function_exists('curl_init')) {
    fwrite(STDERR, "PHP-Erweiterung curl fehlt.\n");
    exit(2);
}

$args = $argv;
array_shift($args);
$opt = [];
$base = null;
foreach ($args as $a) {
    if (preg_match('/^--([a-z-]+)(?:=(.*))?$/', $a, $m)) {
        $opt[$m[1]] = $m[2] ?? true;
    } elseif ($base === null) {
        $base = rtrim($a, '/');
    }
}
if (!$base || !preg_match('~^https?://~', $base)) {
    fwrite(STDERR, "Aufruf: php tools/security-scan.php https://ihre-domain.de [--key=jsk_…] [--read-key=jsk_…] [--foreign-uuid=…] [--aggressive] [--report=bericht.html]\n");
    exit(2);
}

// ---------------- Hilfen ----------------

final class Scan
{
    public static array $results = [];
    public static int $requests = 0;
    public static bool $insecure = false;
    public static string $cookieJar = '';

    /** @return array{status:int, headers:array<string,array>, body:string, url:string, error:string} */
    public static function req(string $method, string $url, array $headers = [], ?string $body = null, bool $follow = false, bool $cookies = false): array
    {
        self::$requests++;
        $ch = curl_init($url);
        $h = [];
        curl_setopt_array($ch, [
            CURLOPT_CUSTOMREQUEST => $method, CURLOPT_RETURNTRANSFER => true, CURLOPT_HEADER => false, CURLOPT_FOLLOWLOCATION => $follow,
            CURLOPT_MAXREDIRS => 5, CURLOPT_TIMEOUT => 20, CURLOPT_CONNECTTIMEOUT => 10, CURLOPT_USERAGENT => 'JS-API-Security-Scan/1.0',
            CURLOPT_SSL_VERIFYPEER => !self::$insecure, CURLOPT_SSL_VERIFYHOST => self::$insecure ? 0 : 2,
            CURLOPT_HTTPHEADER => $headers, CURLOPT_ENCODING => '',
            CURLOPT_HEADERFUNCTION => function ($c, $line) use (&$h) {
                if (str_contains($line, ':')) {
                    [$k, $v] = explode(':', $line, 2);
                    $h[strtolower(trim($k))][] = trim($v);
                } elseif (preg_match('#^HTTP/#', $line)) {
                    $h = []; // bei Weiterleitungen nur die letzten Header behalten
                }
                return strlen($line);
            },
        ]);
        if ($body !== null) {
            curl_setopt($ch, CURLOPT_POSTFIELDS, $body);
        }
        if ($cookies) {
            curl_setopt($ch, CURLOPT_COOKIEJAR, self::$cookieJar);
            curl_setopt($ch, CURLOPT_COOKIEFILE, self::$cookieJar);
        }
        $b = curl_exec($ch);
        $r = ['status' => (int)curl_getinfo($ch, CURLINFO_RESPONSE_CODE), 'headers' => $h, 'body' => is_string($b) ? $b : '',
            'url' => (string)curl_getinfo($ch, CURLINFO_EFFECTIVE_URL), 'error' => curl_error($ch)];
        curl_close($ch);
        return $r;
    }

    public static function h(array $r, string $name): ?string
    {
        return isset($r['headers'][strtolower($name)]) ? implode(', ', $r['headers'][strtolower($name)]) : null;
    }

    public static function json(array $r): ?array
    {
        $j = json_decode($r['body'], true);
        return is_array($j) ? $j : null;
    }

    /** $level: ok | info | low | medium | high | critical */
    public static function add(string $group, string $title, string $level, string $detail = '', string $fix = ''): void
    {
        self::$results[] = compact('group', 'title', 'level', 'detail', 'fix');
        $icon = ['ok' => "\033[32m✓\033[0m", 'info' => "\033[36mi\033[0m", 'low' => "\033[33m!\033[0m", 'medium' => "\033[33m▲\033[0m",
            'high' => "\033[31m✗\033[0m", 'critical' => "\033[41;97m✗\033[0m"][$level];
        $lab = ['ok' => '', 'info' => '', 'low' => ' [niedrig]', 'medium' => ' [mittel]', 'high' => ' [hoch]', 'critical' => ' [KRITISCH]'][$level];
        echo "  $icon $title$lab" . ($detail !== '' && $level !== 'ok' ? "\n      " . str_replace("\n", "\n      ", $detail) : '') . "\n";
    }

    public static function section(string $t): void
    {
        echo "\n\033[1m$t\033[0m\n";
    }

    public static function mask(string $s): string
    {
        return preg_replace('/jsk_[A-Za-z0-9]{4}[A-Za-z0-9]+/', 'jsk_…', $s) ?? $s;
    }
}

Scan::$insecure = !empty($opt['insecure']);
Scan::$cookieJar = tempnam(sys_get_temp_dir(), 'jsscan');
$key = is_string($opt['key'] ?? null) ? $opt['key'] : null;
$readKey = is_string($opt['read-key'] ?? null) ? $opt['read-key'] : null;
$foreign = is_string($opt['foreign-uuid'] ?? null) ? strtolower($opt['foreign-uuid']) : null;
$api = $base . '/api/v1';
$https = str_starts_with($base, 'https://');
$t0 = microtime(true);
$leakRe = '/(Fatal error|Warning<\/b>|Notice<\/b>|Stack trace|PDOException|SQLSTATE|Uncaught |\.php:\d+|\/home\/[a-z0-9_-]+\/|\/var\/www\/)/i';

echo "\n\033[1mJS-API Sicherheits-Scan\033[0m – " . Scan::mask($base) . "  (" . date('d.m.Y H:i') . ")\n";
$home = Scan::req('GET', $base . '/');
if ($home['status'] === 0) {
    fwrite(STDERR, "Nicht erreichbar: {$home['error']}\n");
    exit(2);
}

// ================= 1. Transport =================
Scan::section('1. Verschlüsselung (HTTPS)');
if ($https) {
    Scan::add('tls', 'TLS-Zertifikat gültig', 'ok');
    $plain = Scan::req('GET', 'http://' . substr($base, 8) . '/');
    $loc = (string)Scan::h($plain, 'location');
    if ($plain['status'] === 0) {
        Scan::add('tls', 'HTTP (Port 80) nicht erreichbar', 'info', 'Nur HTTPS erreichbar – in Ordnung.');
    } elseif (in_array($plain['status'], [301, 302, 307, 308], true) && str_starts_with($loc, 'https://')) {
        Scan::add('tls', 'HTTP leitet auf HTTPS um', 'ok');
    } else {
        Scan::add('tls', 'HTTP leitet nicht auf HTTPS um', 'medium', "Status {$plain['status']} ohne Weiterleitung.", 'Beim Hoster „HTTPS erzwingen“ aktivieren oder Weiterleitung in .htaccess.');
    }
    $hsts = Scan::h($home, 'strict-transport-security');
    if ($hsts && preg_match('/max-age=(\d+)/', $hsts, $m) && (int)$m[1] >= 15552000) {
        Scan::add('tls', 'HSTS aktiv (' . round($m[1] / 86400) . ' Tage)', 'ok');
    } else {
        Scan::add('tls', 'HSTS fehlt oder zu kurz', 'low', $hsts ? "Header: $hsts" : 'Kein Strict-Transport-Security-Header.', 'Admin → System → „HSTS aktivieren“.');
    }
} else {
    Scan::add('tls', 'Kein HTTPS (Adresse beginnt mit http://)', str_contains($base, '127.0.0.1') || str_contains($base, 'localhost') ? 'info' : 'high',
        'Passwörter, Sitzungen und API-Schlüssel würden unverschlüsselt übertragen.', 'TLS-Zertifikat (z. B. Let’s Encrypt) beim Hoster aktivieren.');
}

// ================= 2. Sicherheits-Header =================
Scan::section('2. Sicherheits-Header');
$login = Scan::req('GET', $base . '/login', [], null, false, true);
$need = [
    'content-security-policy' => ['Content-Security-Policy', 'medium', 'Schützt vor eingeschleustem JavaScript (XSS).'],
    'x-content-type-options' => ['X-Content-Type-Options: nosniff', 'low', 'Verhindert, dass Browser Dateitypen erraten.'],
    'referrer-policy' => ['Referrer-Policy', 'low', 'Verhindert, dass Adressen mit Tokens an fremde Seiten gehen.'],
    'permissions-policy' => ['Permissions-Policy', 'info', 'Schränkt Browser-Funktionen (Kamera, Mikrofon …) ein.'],
];
foreach ($need as $hn => [$label, $lvl, $why]) {
    $v = Scan::h($login, $hn);
    if ($v) {
        Scan::add('headers', $label . ' gesetzt', 'ok');
        if ($hn === 'content-security-policy' && preg_match("/script-src[^;]*'unsafe-eval'/", $v)) {
            Scan::add('headers', "CSP erlaubt 'unsafe-eval'", 'low', $v, 'eval aus der CSP entfernen.');
        }
    } else {
        Scan::add('headers', $label . ' fehlt', $lvl, $why);
    }
}
$xfo = Scan::h($login, 'x-frame-options');
$csp = (string)Scan::h($login, 'content-security-policy');
if ($xfo || str_contains($csp, 'frame-ancestors')) {
    Scan::add('headers', 'Schutz vor Clickjacking (Login-Seite nicht einbettbar)', 'ok');
} else {
    Scan::add('headers', 'Login-Seite in fremden Seiten einbettbar (Clickjacking)', 'medium', 'Weder X-Frame-Options noch frame-ancestors.', "X-Frame-Options: DENY bzw. CSP frame-ancestors 'none'.");
}
foreach (['x-powered-by', 'server'] as $hn) {
    $v = Scan::h($home, $hn);
    if ($v && preg_match('/\d+\.\d+/', $v)) {
        Scan::add('headers', "Header „{$hn}“ verrät Versionsnummer", 'low', "$hn: $v", $hn === 'x-powered-by' ? 'php.ini: expose_php = Off' : 'ServerTokens Prod (Apache) bzw. beim Hoster abschalten.');
    }
}
$apiIdx = Scan::req('GET', $api);
if (Scan::h($apiIdx, 'access-control-allow-origin') === '*' && Scan::h($apiIdx, 'access-control-allow-credentials') === 'true') {
    Scan::add('headers', 'API: CORS mit * UND Credentials', 'high', 'Fremde Seiten könnten im Namen angemeldeter Nutzer Daten lesen.', 'Access-Control-Allow-Credentials entfernen.');
} else {
    Scan::add('headers', 'API-CORS ohne Cookies (öffentliche API, Schlüssel nötig)', 'ok');
}
$webCors = Scan::req('GET', $base . '/account', ['Origin: https://evil.example']);
if (Scan::h($webCors, 'access-control-allow-origin')) {
    Scan::add('headers', 'Konto-Seiten senden CORS-Freigabe', 'high', 'Access-Control-Allow-Origin: ' . Scan::h($webCors, 'access-control-allow-origin'), 'CORS nur für /api/ setzen.');
}

// ================= 3. Cookies =================
Scan::section('3. Sitzungs-Cookie');
$sc = Scan::h($login, 'set-cookie');
if (!$sc) {
    Scan::add('cookies', 'Login-Seite setzt kein Cookie (nicht prüfbar)', 'info');
} else {
    foreach (explode(', ', $sc) as $c) {
        if (!preg_match('/^([^=]+)=/', $c, $m)) {
            continue;
        }
        $name = trim($m[1]);
        $lc = strtolower($c);
        $miss = [];
        if (!str_contains($lc, 'httponly')) {
            $miss[] = 'HttpOnly';
        }
        if ($https && !str_contains($lc, 'secure')) {
            $miss[] = 'Secure';
        }
        if (!str_contains($lc, 'samesite=lax') && !str_contains($lc, 'samesite=strict')) {
            $miss[] = 'SameSite=Lax/Strict';
        }
        if ($miss) {
            Scan::add('cookies', "Cookie „{$name}“ ohne " . implode(', ', $miss), in_array('Secure', $miss, true) || in_array('HttpOnly', $miss, true) ? 'medium' : 'low',
                $c, in_array('Secure', $miss, true) ? 'In app/config.php app.url mit https:// eintragen (dann wird Secure gesetzt).' : '');
        } else {
            Scan::add('cookies', "Cookie „{$name}“: HttpOnly, " . ($https ? 'Secure, ' : '') . 'SameSite', 'ok');
        }
    }
}

// ================= 4. Erreichbare interne Dateien =================
Scan::section('4. Interne Dateien und Ordner von außen erreichbar?');
$paths = [
    '/app/config.php' => 'critical', '/config.php' => 'critical', '/app/config.sample.php' => 'low', '/storage/dev.sqlite' => 'critical',
    '/storage/.schema_version' => 'medium', '/storage/' => 'high', '/storage/backups/' => 'critical', '/storage/logs/' => 'high',
    '/database/schema.mysql.sql' => 'medium', '/.git/HEAD' => 'high', '/.git/config' => 'high', '/.env' => 'critical', '/composer.json' => 'low',
    '/package.json' => 'low', '/README.md' => 'info', '/tests/security.php' => 'medium', '/tools/security-scan.php' => 'low', '/app/' => 'high',
    '/app/Core/Db.php' => 'high', '/public/index.php' => 'info', '/phpinfo.php' => 'high', '/info.php' => 'high', '/server-status' => 'medium',
    '/.htaccess' => 'medium', '/backup.zip' => 'high', '/RestAPI.zip' => 'high',
];
$exposed = 0;
foreach ($paths as $p => $lvl) {
    $r = Scan::req('GET', $base . $p);
    $b = $r['body'];
    $hit = false;
    if ($r['status'] === 200) {
        // Inhalt prüfen – manche Hoster liefern auf alles 200 mit der Startseite
        $hit = match (true) {
            str_ends_with($p, '.php') => str_contains($b, '<?php') || str_contains($b, "'db'") || stripos($b, 'phpinfo()') !== false || str_contains($b, 'PHP Version'),
            str_ends_with($p, '.sqlite') => str_starts_with($b, 'SQLite format'),
            str_ends_with($p, '/') => (bool)preg_match('/Index of|Parent Directory|<title>Directory listing/i', $b),
            $p === '/.git/HEAD' => str_starts_with($b, 'ref:'),
            $p === '/.git/config' => str_contains($b, '[core]'),
            $p === '/.env' => (bool)preg_match('/^[A-Z_]+=/m', $b),
            $p === '/.htaccess' => stripos($b, 'RewriteEngine') !== false,
            $p === '/server-status' => stripos($b, 'Apache Server Status') !== false,
            str_ends_with($p, '.zip') => str_starts_with($b, "PK\x03\x04"),
            str_ends_with($p, '.sql') => stripos($b, 'CREATE TABLE') !== false,
            str_ends_with($p, '.json') => str_contains($b, '"name"'),
            $p === '/storage/.schema_version' => (bool)preg_match('/^\d+$/', trim($b)),
            default => !str_contains($b, '<!DOCTYPE html') && strlen($b) > 0,
        };
    }
    if ($hit) {
        $exposed++;
        Scan::add('files', "$p ist öffentlich abrufbar", $lvl, 'Status 200, Inhalt: ' . Scan::mask(mb_substr(preg_replace('/\s+/', ' ', strip_tags($b)), 0, 120)),
            'DocumentRoot auf den Ordner public/ stellen. Falls das nicht geht: die .htaccess im Hauptverzeichnis muss mit hochgeladen sein (sperrt app/, storage/ …).');
    }
}
if (!$exposed) {
    Scan::add('files', count($paths) . ' typische interne Pfade geprüft – nichts erreichbar', 'ok');
}
$assets = Scan::req('GET', $base . '/assets/');
if ($assets['status'] === 200 && preg_match('/Index of/i', $assets['body'])) {
    Scan::add('files', 'Verzeichnisliste unter /assets/ sichtbar', 'low', '', 'Options -Indexes in .htaccess.');
}
$inst = Scan::req('GET', $base . '/install.php');
if ($inst['status'] === 200 && preg_match('/<form[^>]+method="post"/i', $inst['body']) && stripos($inst['body'], 'password') !== false && !preg_match('/bereits installiert|already installed/i', $inst['body'])) {
    Scan::add('files', 'Installer /install.php ist offen', 'critical', 'Jeder könnte die Anwendung neu installieren und ein Admin-Konto anlegen.', 'Installation abschließen oder public/install.php löschen.');
} else {
    Scan::add('files', 'Installer gesperrt', 'ok');
}

// ================= 5. Anmeldung & Zugriffsschutz =================
Scan::section('5. Anmeldung und Zugriffsschutz');
foreach (['/account', '/account/keys', '/admin', '/admin/settings', '/admin/system', '/admin/audit'] as $p) {
    $r = Scan::req('GET', $base . $p);
    $loc = (string)Scan::h($r, 'location');
    $ok = (in_array($r['status'], [301, 302, 303], true) && str_contains($loc, 'login')) || in_array($r['status'], [401, 403, 404], true);
    if (!$ok && $r['status'] === 200 && preg_match('/name="password"|type="password"/', $r['body'])) {
        $ok = true; // Anmeldeformular direkt ausgeliefert
    }
    $ok ? Scan::add('auth', "$p ohne Anmeldung gesperrt", 'ok') : Scan::add('auth', "$p ohne Anmeldung erreichbar", 'critical', "Status {$r['status']}", 'Zugriffsprüfung im Controller.');
}
foreach (['GET /api/v1/me' => ['GET', '/me'], 'GET /api/v1/instances' => ['GET', '/instances'], 'POST /api/v1/instances' => ['POST', '/instances'],
          'POST /api/v1/run/hash-digest/calc' => ['POST', '/run/hash-digest/calc']] as $label => [$m, $p]) {
    $r = Scan::req($m, $api . $p, ['Content-Type: application/json'], $m === 'POST' ? '{"module":"counter-int","data":"x"}' : null);
    in_array($r['status'], [401, 403], true) ? Scan::add('auth', "$label ohne Schlüssel → {$r['status']}", 'ok')
        : Scan::add('auth', "$label ohne Schlüssel → {$r['status']}", 'high', mb_substr($r['body'], 0, 150), 'Alle API-Endpunkte müssen einen API-Benutzer verlangen.');
}
$r = Scan::req('GET', $api . '/me', ['Authorization: Bearer jsk_' . bin2hex(random_bytes(24))]);
$r['status'] === 401 ? Scan::add('auth', 'Erfundener API-Schlüssel wird abgelehnt', 'ok') : Scan::add('auth', 'Erfundener API-Schlüssel → ' . $r['status'], 'critical');
$r = Scan::req('POST', $base . '/mcp', ['Content-Type: application/json'], '{"jsonrpc":"2.0","id":1,"method":"tools/list"}');
if ($r['status'] === 404) {
    Scan::add('auth', 'MCP-Schnittstelle nicht vorhanden (ältere Version)', 'info');
} else {
    $r['status'] === 401 ? Scan::add('auth', 'MCP ohne Schlüssel → 401', 'ok') : Scan::add('auth', 'MCP ohne Schlüssel → ' . $r['status'], 'high', mb_substr($r['body'], 0, 150));
}
$r = Scan::req('GET', $base . '/feed/f' . bin2hex(random_bytes(20)) . '/json');
in_array($r['status'], [404, 410], true) ? Scan::add('auth', 'Erratener Feed-Link → ' . $r['status'], 'ok') : Scan::add('auth', 'Erratener Feed-Link → ' . $r['status'], 'high');
$r = Scan::req('GET', $base . '/i/00000000-0000-4000-8000-000000000000');
in_array($r['status'], [302, 303, 401, 403, 404], true) ? Scan::add('auth', 'Unbekannte Instanz-UUID verrät nichts', 'ok') : Scan::add('auth', 'Unbekannte Instanz → ' . $r['status'], 'low');

// CSRF: Login ohne Token
$r = Scan::req('POST', $base . '/login', ['Content-Type: application/x-www-form-urlencoded'], 'email=scan%40example.invalid&password=x', false, true);
$loc = (string)Scan::h($r, 'location');
if (in_array($r['status'], [400, 403, 419], true) || preg_match('/csrf|abgelaufen|expired|ungültig/i', $r['body'] . $loc)) {
    Scan::add('auth', 'Formular ohne CSRF-Token wird abgelehnt', 'ok');
} else {
    Scan::add('auth', 'Login-Formular ohne CSRF-Token: Status ' . $r['status'], 'low', 'Konnte die CSRF-Prüfung nicht eindeutig erkennen – bitte manuell prüfen.');
}

// Offene Weiterleitung
$open = false;
foreach (['/login?next=https://evil.example', '/login?redirect=https://evil.example', '/login?return=//evil.example', '/lang/de?to=https://evil.example', '/lang/de'] as $p) {
    $r = Scan::req('GET', $base . $p, $p === '/lang/de' ? ['Referer: https://evil.example/x'] : []);
    $loc = (string)Scan::h($r, 'location');
    if (preg_match('~^(https?:)?//evil\.example~i', $loc)) {
        $open = true;
        Scan::add('auth', "Offene Weiterleitung über $p", 'medium', "Location: $loc", 'Nur relative Ziele bzw. die eigene Domain erlauben.');
    }
}
if (!$open) {
    Scan::add('auth', 'Keine offene Weiterleitung gefunden', 'ok');
}

// ================= 6. Eingaben (XSS, SQL, Pfade) =================
Scan::section('6. Eingaben: XSS, SQL-Fehler, Pfad-Tricks');
$mark = 'jsx' . bin2hex(random_bytes(3));
$xss = "\"><svg/onload=alert(1)>$mark'";
$reflect = 0;
foreach (['/modules?q=' => 'Modulsuche', '/docs?q=' => 'Doku', '/login?email=' => 'Login', '/playground?module=' => 'Spielwiese'] as $p => $lab) {
    $r = Scan::req('GET', $base . $p . rawurlencode($xss));
    if (str_contains($r['body'], '<svg/onload=alert(1)>' . $mark)) {
        $reflect++;
        Scan::add('input', "Reflektiertes XSS in $lab ($p)", 'high', 'Eingabe erscheint ungefiltert im HTML.', 'Ausgabe mit e()/htmlspecialchars maskieren.');
    }
}
if (!$reflect) {
    Scan::add('input', 'Keine ungefilterte Ausgabe von Suchbegriffen (4 Stellen)', 'ok');
}
$sqlLeak = 0;
foreach (["/modules?q=" . rawurlencode("x' OR '1'='1"), "/modules?cat=" . rawurlencode("'\""), '/modules/' . rawurlencode("x'--")] as $p) {
    $r = Scan::req('GET', $base . $p);
    if (preg_match('/SQLSTATE|syntax error|PDOException|mysql_|MariaDB server version/i', $r['body'])) {
        $sqlLeak++;
        Scan::add('input', "SQL-Fehlermeldung bei $p", 'high', mb_substr(strip_tags($r['body']), 0, 200), 'Prepared Statements verwenden, Fehlermeldungen nicht ausgeben.');
    }
}
$sqlLeak ?: Scan::add('input', 'Keine SQL-Fehlermeldungen bei Sonderzeichen', 'ok');
$trav = 0;
foreach (['/modules/..%2f..%2fapp%2fconfig.php', '/assets/..%2f..%2fapp%2fconfig.php', '/assets/%2e%2e/%2e%2e/app/config.php', '/i/..%2f..%2fapp%2fconfig'] as $p) {
    $r = Scan::req('GET', $base . $p);
    if ($r['status'] === 200 && (str_contains($r['body'], '<?php') || str_contains($r['body'], "'db'"))) {
        $trav++;
        Scan::add('input', "Pfad-Traversal liefert Dateiinhalt: $p", 'critical');
    }
}
$trav ?: Scan::add('input', 'Keine Pfad-Traversal-Treffer', 'ok');
$r = Scan::req('POST', $api . '/instances', ['Content-Type: application/json'], '{kaputt');
$r2 = Scan::req('GET', $base . '/gibt-es-nicht-' . $mark);
$r3 = Scan::req('GET', $api . '/i/' . str_repeat('x', 300));
$leak = 0;
foreach ([$r, $r2, $r3] as $x) {
    if (preg_match($leakRe, $x['body'], $mm)) {
        $leak++;
        Scan::add('input', 'Fehlerseite verrät interne Details', 'medium', 'Gefunden: ' . $mm[1], "In app/config.php 'debug' => false; display_errors = Off.");
    }
}
$leak ?: Scan::add('input', 'Fehlerseiten verraten keine Pfade oder Stacktraces', 'ok');
$tr = Scan::req('TRACE', $base . '/');
$tr['status'] === 200 && str_contains($tr['body'], 'TRACE') ? Scan::add('input', 'HTTP TRACE aktiv', 'low', '', 'TraceEnable Off') : Scan::add('input', 'HTTP TRACE deaktiviert', 'ok');

// ================= 7. Mit API-Schlüssel =================
if ($key || $readKey) {
    Scan::section('7. Mit API-Schlüssel');
}
$created = null;
if ($key) {
    $auth = ['Authorization: Bearer ' . $key, 'Content-Type: application/json'];
    $me = Scan::req('GET', $api . '/me', $auth);
    $mj = Scan::json($me);
    if ($me['status'] !== 200) {
        Scan::add('key', 'Schlüssel (--key) funktioniert nicht: ' . $me['status'], 'info', Scan::mask(mb_substr($me['body'], 0, 150)));
    } else {
        Scan::add('key', 'Schlüssel gültig (Recht: ' . ($mj['data']['api_user']['permission'] ?? '?') . ')', 'ok');
        foreach (['password_hash', 'key_hash', 'totp_secret', 'mfa_secret'] as $f) {
            if (str_contains($me['body'], '"' . $f . '"')) {
                Scan::add('key', "/me liefert internes Feld „{$f}“", 'high', '', 'Feld aus der Antwort entfernen.');
            }
        }
        $q = Scan::req('GET', $api . '/me?api_key=' . rawurlencode($key));
        if ($q['status'] === 200) {
            Scan::add('key', 'Schlüssel wird auch als ?api_key= in der Adresse akzeptiert', 'info', 'Praktisch für Geräte/KI-Connectoren ohne Header, landet aber leichter in Protokollen.', 'Für solche Fälle eigene API-Benutzer mit wenig Rechten verwenden.');
        }
        // Test-Instanz anlegen (wird am Ende gelöscht)
        $c = Scan::req('POST', $api . '/instances', $auth, json_encode(['module' => 'counter-int', 'title' => 'Sicherheits-Scan (wird gelöscht)']));
        $cj = Scan::json($c);
        if ($c['status'] === 201 && !empty($cj['data']['uuid'])) {
            $created = $cj['data']['uuid'];
            Scan::add('key', 'Test-Instanz angelegt', 'ok');
            $r = Scan::req('GET', $api . '/i/' . $created . '/' . 'get', $auth);
            str_contains((string)Scan::h($r, 'content-type'), 'application/json') ? Scan::add('key', 'API antwortet als JSON (kein HTML-Kontext)', 'ok') : Scan::add('key', 'API-Antwort nicht als JSON ausgezeichnet', 'low', (string)Scan::h($r, 'content-type'));
            // Instanz-Passwort als zweiter Faktor
            $pw = Scan::req('PUT', $api . '/i/' . $created . '/password', $auth, json_encode(['new_password' => 'Scan-' . $mark]));
            if ($pw['status'] === 200) {
                $no = Scan::req('GET', $api . '/i/' . $created, $auth);
                $wrong = Scan::req('GET', $api . '/i/' . $created, array_merge($auth, ['X-Password: falsch']));
                $right = Scan::req('GET', $api . '/i/' . $created, array_merge($auth, ['X-Password: Scan-' . $mark]));
                ($no['status'] === 401 && in_array($wrong['status'], [401, 403], true) && $right['status'] === 200)
                    ? Scan::add('key', "Instanz-Passwort wird erzwungen (ohne → {$no['status']}, falsch → {$wrong['status']}, richtig → 200)", 'ok')
                    : Scan::add('key', "Instanz-Passwort: ohne {$no['status']}, falsch {$wrong['status']}, richtig {$right['status']}", 'high', '', 'Guard::authorize prüfen.');
                // Ein falscher Feldname darf den Schutz nicht still entfernen
                Scan::req('PUT', $api . '/i/' . $created . '/password', array_merge($auth, ['X-Password: Scan-' . $mark]), json_encode(['password' => 'tippfehler']));
                $still = Scan::req('GET', $api . '/i/' . $created, $auth);
                $still['status'] === 401 ? Scan::add('key', 'Tippfehler beim Passwort-Ändern entfernt den Schutz nicht', 'ok')
                    : Scan::add('key', 'Aufruf ohne „new_password“ hat den Passwortschutz entfernt', 'medium', '', 'Feld new_password verpflichtend machen (ab v3.2.1 behoben).');
            } else {
                Scan::add('key', 'Instanz-Passwort konnte nicht gesetzt werden (' . $pw['status'] . ')', 'info', Scan::mask(mb_substr($pw['body'], 0, 150)));
            }
            $r = Scan::req('GET', $base . '/d/' . $created);
            in_array($r['status'], [302, 303, 401, 403], true) || preg_match('/type="password"|anmelden|login/i', $r['body']) ? Scan::add('key', 'Großanzeige fremder Instanz ohne Anmeldung gesperrt', 'ok')
                : Scan::add('key', 'Großanzeige ohne Anmeldung erreichbar: ' . $r['status'], 'medium');
        } else {
            Scan::add('key', 'Test-Instanz konnte nicht angelegt werden (' . $c['status'] . ') – Instanz-Tests übersprungen', 'info', Scan::mask(mb_substr($c['body'], 0, 150)), 'Für diese Tests einen API-Benutzer mit Recht „Verwalten“ angeben.');
        }
        if ($foreign) {
            $r = Scan::req('GET', $api . '/i/' . $foreign, $auth);
            $r2 = Scan::req('POST', $api . '/i/' . $foreign . '/inc', $auth, '{}');
            (in_array($r['status'], [401, 403, 404], true) && in_array($r2['status'], [401, 403, 404], true))
                ? Scan::add('key', "Fremde Instanz nicht lesbar/änderbar ({$r['status']}/{$r2['status']})", 'ok')
                : Scan::add('key', "FREMDE INSTANZ ZUGREIFBAR ({$r['status']}/{$r2['status']})", 'critical', 'Konto A kann eine Instanz von Konto B lesen oder ändern.', 'Eigentümer-Prüfung in Guard::authorize.');
        } else {
            Scan::add('key', 'Zugriff auf fremde Instanzen nicht geprüft', 'info', 'Mit --foreign-uuid=<UUID einer Instanz eines anderen Kontos> testen.');
        }
        $mcp = Scan::req('POST', $base . '/mcp', $auth, '{"jsonrpc":"2.0","id":1,"method":"tools/list"}');
        $tj = Scan::json($mcp);
        if ($mcp['status'] === 200 && isset($tj['result']['tools'])) {
            $names = array_column($tj['result']['tools'], 'name');
            array_filter($names, fn($n) => str_contains($n, 'delete')) ? Scan::add('key', 'MCP bietet ein Lösch-Werkzeug an', 'medium')
                : Scan::add('key', 'MCP aktiv: ' . count($names) . ' Werkzeuge, kein Löschen', 'ok');
        } elseif ($mcp['status'] === 403) {
            Scan::add('key', 'MCP: Schlüssel ohne KI-Freigabe wird abgelehnt', 'ok');
        }
    }
}
if ($readKey) {
    $ra = ['Authorization: Bearer ' . $readKey, 'Content-Type: application/json'];
    $r = Scan::req('POST', $api . '/instances', $ra, json_encode(['module' => 'counter-int']));
    in_array($r['status'], [401, 403], true) ? Scan::add('key', 'Lese-Schlüssel darf keine Instanz anlegen', 'ok') : Scan::add('key', 'Lese-Schlüssel kann Instanzen anlegen: ' . $r['status'], 'high');
    if ($created) {
        $r = Scan::req('POST', $api . '/i/' . $created . '/inc', array_merge($ra, ['X-Password: Scan-' . $mark]), '{}');
        in_array($r['status'], [401, 403, 404], true) ? Scan::add('key', 'Lese-Schlüssel darf nichts ändern', 'ok') : Scan::add('key', 'Lese-Schlüssel konnte schreiben: ' . $r['status'], 'high');
    }
}

// ================= 8. Drosselung (nur mit --aggressive) =================
Scan::section('8. Schutz gegen Durchprobieren');
if (!empty($opt['aggressive'])) {
    // Login: falsche Passwörter für eine nicht existierende Adresse
    $blocked = false;
    for ($i = 1; $i <= 25 && !$blocked; $i++) {
        $f = Scan::req('GET', $base . '/login', [], null, false, true);
        preg_match('/name="_csrf" value="([^"]+)"/', $f['body'], $m);
        $r = Scan::req('POST', $base . '/login', ['Content-Type: application/x-www-form-urlencoded'],
            http_build_query(['_csrf' => $m[1] ?? '', 'email' => 'scan-' . $mark . '@example.invalid', 'password' => 'falsch' . $i]), true, true);
        if ($r['status'] === 429 || preg_match('/zu viele|too many|versuchen sie es (später|in)/i', $r['body'])) {
            $blocked = true;
            Scan::add('rate', "Login wird nach $i Fehlversuchen gedrosselt", 'ok');
        }
    }
    $blocked ?: Scan::add('rate', 'Login nach 25 Fehlversuchen nicht gedrosselt', 'medium', '', 'Drossel je IP und je E-Mail-Adresse.');
    $blocked = false;
    for ($i = 1; $i <= 40 && !$blocked; $i++) {
        $r = Scan::req('GET', $api . '/me', ['Authorization: Bearer jsk_' . bin2hex(random_bytes(24))]);
        $blocked = $r['status'] === 429;
    }
    $blocked ? Scan::add('rate', 'Raten von API-Schlüsseln wird gedrosselt', 'ok')
        : Scan::add('rate', 'Ungültige API-Schlüssel: auch nach 40 Versuchen keine Drossel', 'low', 'Bei 48 Zeichen Zufall praktisch nicht erratbar, Drossel wäre aber zusätzlicher Schutz.');
} else {
    Scan::add('rate', 'Übersprungen (mit --aggressive aktivieren; sperrt die eigene IP evtl. kurz)', 'info');
}

// ---------------- Aufräumen & Bericht ----------------
if ($created && $key) {
    $d = Scan::req('DELETE', $api . '/i/' . $created, ['Authorization: Bearer ' . $key, 'X-Password: Scan-' . $mark]);
    echo "\n" . ($d['status'] === 200 ? '  Test-Instanz wieder gelöscht.' : "  Hinweis: Test-Instanz $created bitte von Hand löschen (Status {$d['status']}).") . "\n";
}
@unlink(Scan::$cookieJar);

$count = array_count_values(array_column(Scan::$results, 'level'));
$order = ['critical' => 'kritisch', 'high' => 'hoch', 'medium' => 'mittel', 'low' => 'niedrig', 'info' => 'Hinweise', 'ok' => 'bestanden'];
echo "\n\033[1mErgebnis\033[0m: ";
echo implode(' · ', array_map(fn($k) => ($count[$k] ?? 0) . ' ' . $order[$k], array_keys($order)));
printf("  (%d Anfragen, %.1f s)\n", Scan::$requests, microtime(true) - $t0);

if (is_string($opt['report'] ?? null)) {
    $file = $opt['report'];
    if (str_ends_with($file, '.json')) {
        file_put_contents($file, json_encode(['target' => Scan::mask($base), 'date' => date('c'), 'summary' => $count, 'results' => Scan::$results], JSON_PRETTY_PRINT | JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES));
    } else {
        $col = ['critical' => '#b91c1c', 'high' => '#dc2626', 'medium' => '#d97706', 'low' => '#ca8a04', 'info' => '#0284c7', 'ok' => '#16a34a'];
        $rank = array_flip(array_keys($order));
        $rows = Scan::$results;
        usort($rows, fn($a, $b) => $rank[$a['level']] <=> $rank[$b['level']]);
        $esc = fn($s) => htmlspecialchars(Scan::mask((string)$s), ENT_QUOTES);
        $html = '<!DOCTYPE html><html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Sicherheits-Scan ' . $esc($base) . '</title>'
            . '<style>body{font:15px/1.5 system-ui,sans-serif;max-width:960px;margin:2rem auto;padding:0 1rem;color:#0f172a}h1{font-size:1.5rem}table{width:100%;border-collapse:collapse}td{padding:.5rem;border-bottom:1px solid #e2e8f0;vertical-align:top}'
            . '.b{display:inline-block;padding:.1rem .5rem;border-radius:999px;color:#fff;font-size:.75rem;font-weight:600}.s{display:flex;gap:.5rem;flex-wrap:wrap;margin:1rem 0}.d{color:#475569;font-size:.85rem}.f{color:#0f766e;font-size:.85rem}code{background:#f1f5f9;padding:0 .25rem;border-radius:4px}</style>'
            . '<h1>Sicherheits-Scan</h1><p><code>' . $esc($base) . '</code> · ' . date('d.m.Y H:i') . ' · ' . Scan::$requests . ' Anfragen</p><div class="s">';
        foreach ($order as $k => $lab) {
            $html .= '<span class="b" style="background:' . $col[$k] . '">' . ($count[$k] ?? 0) . ' ' . $lab . '</span>';
        }
        $html .= '</div><table>';
        foreach ($rows as $x) {
            $html .= '<tr><td><span class="b" style="background:' . $col[$x['level']] . '">' . $order[$x['level']] . '</span></td><td><strong>' . $esc($x['title']) . '</strong>'
                . ($x['detail'] !== '' ? '<div class="d">' . nl2br($esc($x['detail'])) . '</div>' : '') . ($x['fix'] !== '' ? '<div class="f">→ ' . $esc($x['fix']) . '</div>' : '') . '</td></tr>';
        }
        $html .= '</table><p class="d">Automatischer Scan – ersetzt keinen Penetrationstest. Nur gegen eigene Installationen verwenden.</p></html>';
        file_put_contents($file, $html);
    }
    echo "Bericht: $file\n";
}
exit(($count['critical'] ?? 0) + ($count['high'] ?? 0) > 0 ? 1 : 0);
