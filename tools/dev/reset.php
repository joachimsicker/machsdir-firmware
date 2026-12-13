<?php
// Entwicklungs-Datenbank für Tests vorbereiten: Ratenzähler leeren, Superadmin-Passwort auf DEV_ADMIN_PASS (Standard passwort123).
// Nur für die lokale Dev-Datenbank (storage/dev.sqlite) – niemals auf dem Server ausführen.
require dirname(__DIR__, 2) . '/app/bootstrap.php';
use App\Core\Db;
if (Db::driver() !== 'sqlite' && getenv('FORCE') !== '1') {
    fwrite(STDERR, "Abbruch: keine SQLite-Dev-Datenbank (FORCE=1 zum Erzwingen).\n");
    exit(1);
}
Db::exec('DELETE FROM rate_counters');
$sa = Db::one("SELECT id, email FROM users WHERE role='superadmin' ORDER BY id LIMIT 1");
if ($sa) {
    Db::update('users', ['password_hash' => password_hash(getenv('DEV_ADMIN_PASS') ?: 'passwort123', PASSWORD_DEFAULT)], 'id=?', [$sa['id']]);
    echo "Superadmin {$sa['email']} zurückgesetzt, Ratenzähler geleert.\n";
}
