<?php
/**
 * Fehlende Übersetzungen mit DeepL ergänzen.
 *
 *   php tools/dev/translate.php --dry                       nur zählen (kein Schlüssel nötig)
 *   DEEPL_KEY=xxxx:fx php tools/dev/translate.php           alle Zusatzsprachen (alles außer de/en)
 *   DEEPL_KEY=… php tools/dev/translate.php --lang=el,fr    nur diese Sprachen
 *   … --only=keys | --only=tx                               nur Oberflächentexte bzw. nur Module & Co.
 *   … --limit=200                                           höchstens so viele Texte je Sprache (zum Ausprobieren)
 *   … --formality=less|more                                 du/Sie, wo DeepL das kann (Standard: less wie im Deutschen)
 *
 * Quelle ist Englisch. Was schon übersetzt ist, bleibt unverändert.
 *  1. Oberflächentexte: fehlende Schlüssel aus app/lang/en.php → werden ans Ende von app/lang/<xx>.php angehängt.
 *  2. Zweisprachige Texte im Code (Module, Rechner, Bauanleitungen …) → app/lang/tx/<xx>.php (md5 des englischen Texts).
 *     Quellen: alle Module aus der Registry plus app/lang/tx/_sources.json. Die Datei füllt der Sammelmodus:
 *     Dev-Server mit JSAPI_TX_COLLECT=1 starten, dann PAGES_LANG=fr php tools/dev/pages-check.php.
 * Platzhalter ({n}, {{now}}), `Code`, Adressen und HTML bleiben geschützt; Zeilenumbrüche bleiben erhalten.
 * Kostenlose DeepL-Schlüssel enden auf „:fx“ (500.000 Zeichen im Monat) und nutzen api-free.deepl.com.
 */
declare(strict_types=1);

require dirname(__DIR__, 2) . '/app/bootstrap.php';

$opt = getopt('', ['dry', 'lang:', 'only:', 'limit:', 'formality:', 'key:']);
$dry = isset($opt['dry']);
$key = (string)($opt['key'] ?? getenv('DEEPL_KEY') ?: '');
$langDir = APP_DIR . '/lang';
$codes = ['fr' => 'FR', 'es' => 'ES', 'it' => 'IT', 'nl' => 'NL', 'pl' => 'PL', 'tr' => 'TR', 'el' => 'EL', 'pt' => 'PT-PT', 'cs' => 'CS', 'da' => 'DA',
    'sv' => 'SV', 'fi' => 'FI', 'nb' => 'NB', 'hu' => 'HU', 'ro' => 'RO', 'bg' => 'BG', 'uk' => 'UK', 'ru' => 'RU', 'ja' => 'JA', 'zh' => 'ZH', 'ko' => 'KO'];
$langs = isset($opt['lang']) ? array_filter(array_map('trim', explode(',', (string)$opt['lang'])))
    : array_values(array_diff(array_map(fn($f) => basename($f, '.php'), glob($langDir . '/*.php') ?: []), ['de', 'en']));
$only = (string)($opt['only'] ?? '');
$limit = (int)($opt['limit'] ?? 0);
$formality = ['less' => 'prefer_less', 'more' => 'prefer_more'][(string)($opt['formality'] ?? 'less')] ?? 'prefer_less';
if (!$dry && $key === '') {
    fwrite(STDERR, "DeepL-Schlüssel fehlt: DEEPL_KEY=… php tools/dev/translate.php (oder --dry zum Zählen)\n");
    exit(1);
}
$en = require $langDir . '/en.php';
unset($en['_name']);

// Quellen für zweisprachige Texte im Code
$txSrc = [];
if ($only !== 'keys') {
    foreach (App\Modules\Registry::all() as $m) {
        foreach (['name', 'desc'] as $f) {
            $s = is_array($m[$f] ?? null) ? (string)($m[$f]['en'] ?? '') : '';
            if ($s !== '') {
                $txSrc[md5($s)] = $s;
            }
        }
    }
    $sf = $langDir . '/tx/_sources.json';
    if (is_file($sf)) {
        $txSrc += json_decode((string)file_get_contents($sf), true) ?: [];
    }
}

/** Text für DeepL vorbereiten: Schutzbereiche durch <x i="n"/> ersetzen, Rest XML-sicher machen. */
function protect(string $s, ?array &$keep): string
{
    $keep = [];
    $re = '/(`[^`]*`|\{\{[^}]*\}\}?|\{[a-z0-9_.]+\}|https?:\/\/[^\s<>"]+|<[^>]+>|\*\*|\n)/iu';
    $parts = preg_split($re, $s, -1, PREG_SPLIT_DELIM_CAPTURE);
    $out = '';
    foreach ($parts as $i => $p) {
        if ($i % 2) {
            $keep[] = $p;
            $out .= '<x i="' . (count($keep) - 1) . '"/>';
        } else {
            $out .= htmlspecialchars($p, ENT_NOQUOTES | ENT_XML1, 'UTF-8');
        }
    }
    return $out;
}

function restore(string $s, array $keep): ?string
{
    $found = 0;
    $s = preg_replace_callback('/<x i="(\d+)"\s*\/>|<x i="(\d+)"><\/x>/', function ($m) use ($keep, &$found) {
        $i = (int)($m[1] !== '' ? $m[1] : $m[2]);
        $found++;
        return $keep[$i] ?? '';
    }, $s);
    if ($found !== count($keep) || str_contains((string)$s, '<x ')) {
        return null; // Schutzbereich verloren → lieber Englisch lassen
    }
    return html_entity_decode((string)$s, ENT_QUOTES | ENT_XML1, 'UTF-8');
}

/** @param string[] $texts @return array<int,?string> */
function deepl(array $texts, string $target, string $key, string $formality): array
{
    $host = str_ends_with($key, ':fx') ? 'https://api-free.deepl.com' : 'https://api.deepl.com';
    $prep = [];
    $keeps = [];
    foreach ($texts as $i => $t) {
        $prep[$i] = protect($t, $keeps[$i]);
    }
    $body = json_encode(['text' => array_values($prep), 'source_lang' => 'EN', 'target_lang' => $target, 'tag_handling' => 'xml',
        'ignore_tags' => ['x'], 'formality' => $formality, 'preserve_formatting' => true], JSON_UNESCAPED_UNICODE);
    for ($try = 1; ; $try++) {
        $ch = curl_init($host . '/v2/translate');
        curl_setopt_array($ch, [CURLOPT_POST => true, CURLOPT_POSTFIELDS => $body, CURLOPT_RETURNTRANSFER => true, CURLOPT_TIMEOUT => 120,
            CURLOPT_HTTPHEADER => ['Authorization: DeepL-Auth-Key ' . $key, 'Content-Type: application/json']]);
        $res = (string)curl_exec($ch);
        $code = (int)curl_getinfo($ch, CURLINFO_RESPONSE_CODE);
        curl_close($ch);
        if ($code === 200) {
            break;
        }
        if (in_array($code, [429, 500, 502, 503, 504], true) && $try < 6) {
            sleep(2 ** $try);
            continue;
        }
        throw new RuntimeException("DeepL antwortet mit HTTP $code: " . mb_substr($res, 0, 300) . ($code === 456 ? ' (Kontingent aufgebraucht)' : ''));
    }
    $tr = json_decode($res, true)['translations'] ?? [];
    $out = [];
    foreach (array_keys($texts) as $n => $i) {
        $out[$i] = isset($tr[$n]['text']) ? restore((string)$tr[$n]['text'], $keeps[$i]) : null;
    }
    return $out;
}

/** In Paketen zu höchstens 50 Texten bzw. ~60 KB übersetzen. @return array<string,string> */
function translateAll(array $src, string $target, string $key, string $formality, string $label): array
{
    $done = [];
    $batch = [];
    $size = 0;
    $total = count($src);
    $flush = function () use (&$batch, &$size, &$done, $target, $key, $formality, $label, $total) {
        if (!$batch) {
            return;
        }
        foreach (deepl($batch, $target, $key, $formality) as $k => $t) {
            if ($t !== null && $t !== '') {
                $done[$k] = $t;
            }
        }
        printf("\r  %s: %d / %d", $label, count($done), $total);
        $batch = [];
        $size = 0;
    };
    foreach ($src as $k => $t) {
        $batch[$k] = $t;
        $size += strlen($t);
        if (count($batch) >= 50 || $size > 60000) {
            $flush();
        }
    }
    $flush();
    echo "\n";
    return $done;
}

function phpStr(string $v): string
{
    return "'" . str_replace(['\\', "'"], ['\\\\', "\\'"], $v) . "'";
}

$sumChars = 0;
foreach ($langs as $lang) {
    $file = "$langDir/$lang.php";
    if (!is_file($file) || !isset($codes[$lang])) {
        echo "Überspringe $lang (keine Sprachdatei oder von DeepL nicht unterstützt)\n";
        continue;
    }
    echo "== $lang ==\n";
    // 1. Oberflächentexte
    if ($only !== 'tx') {
        $have = require $file;
        $miss = array_diff_key($en, $have);
        if ($limit) {
            $miss = array_slice($miss, 0, $limit, true);
        }
        $chars = array_sum(array_map('mb_strlen', $miss));
        $sumChars += $chars;
        printf("  Oberfläche: %d fehlende Texte, %s Zeichen\n", count($miss), number_format($chars, 0, ',', '.'));
        if (!$dry && $miss) {
            $done = translateAll($miss, $codes[$lang], $key, $formality, 'Oberfläche');
            if ($done) {
                $s = rtrim((string)file_get_contents($file));
                $s = substr($s, 0, (int)strrpos($s, '];'));
                $s = rtrim($s) . "\n    // --- automatisch übersetzt (DeepL, " . date('Y-m-d') . ") ---\n";
                foreach ($done as $k => $v) {
                    $s .= '    ' . phpStr((string)$k) . ' => ' . phpStr($v) . ",\n";
                }
                file_put_contents($file, $s . "];\n");
                exec('php -l ' . escapeshellarg($file), $o, $rc);
                echo $rc ? "  FEHLER: $file ist kein gültiges PHP mehr – bitte prüfen!\n" : "  {$lang}.php: " . count($done) . " Texte ergänzt\n";
            }
        }
    }
    // 2. Module & Co.
    if ($only !== 'keys') {
        $mf = "$langDir/tx/$lang.php";
        $mem = is_file($mf) ? (array)require $mf : [];
        $miss = array_diff_key($txSrc, $mem);
        if ($limit) {
            $miss = array_slice($miss, 0, $limit, true);
        }
        $chars = array_sum(array_map('mb_strlen', $miss));
        $sumChars += $chars;
        printf("  Module & Co.: %d fehlende Texte, %s Zeichen\n", count($miss), number_format($chars, 0, ',', '.'));
        if (!$dry && $miss) {
            $mem += translateAll($miss, $codes[$lang], $key, $formality, 'Module & Co.');
            ksort($mem);
            @mkdir(dirname($mf), 0775, true);
            $s = "<?php\n// Übersetzungsspeicher für zweisprachige Texte im Code (md5 des englischen Texts => Übersetzung). Erzeugt von tools/dev/translate.php.\nreturn [\n";
            foreach ($mem as $h => $v) {
                $s .= '    ' . phpStr((string)$h) . ' => ' . phpStr((string)$v) . ",\n";
            }
            file_put_contents($mf, $s . "];\n");
            echo "  tx/{$lang}.php: " . count($mem) . " Texte gesamt\n";
        }
    }
}
printf("Zusammen: %s Zeichen%s\n", number_format($sumChars, 0, ',', '.'), $dry ? ' (nur gezählt)' : '');
if (!$dry) {
    $host = str_ends_with($key, ':fx') ? 'https://api-free.deepl.com' : 'https://api.deepl.com';
    $u = json_decode((string)@file_get_contents($host . '/v2/usage', false, stream_context_create(['http' => ['header' => 'Authorization: DeepL-Auth-Key ' . $key]])), true);
    if (isset($u['character_count'])) {
        printf("DeepL-Kontingent: %s von %s Zeichen verbraucht\n", number_format((int)$u['character_count'], 0, ',', '.'), number_format((int)($u['character_limit'] ?? 0), 0, ',', '.'));
    }
}
