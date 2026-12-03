<?php
header("Content-Type: application/json");

if (($_SERVER["REQUEST_METHOD"] ?? "") !== "POST") {
    http_response_code(405);
    echo json_encode(["ok" => false, "error" => "Use the settings page."]);
    exit;
}

$which = $_POST["which"] ?? "";
$confirm = $_POST["confirm"] ?? "";
if ($confirm !== "yes" || !in_array($which, ["mlx", "bmp", "both"], true)) {
    http_response_code(400);
    echo json_encode(["ok" => false, "error" => "Type yes to delete those records."]);
    exit;
}

$id = bin2hex(random_bytes(16));
$request = "/var/www/html/coolohio/.skytemp-delete.json";
$status = "/var/www/html/coolohio/skytemp/delete-status.json";
$payload = json_encode(["id" => $id, "which" => $which, "confirm" => "yes"]);
$tmp = $request . "." . $id;
if (file_put_contents($tmp, $payload) === false || !rename($tmp, $request)) {
    @unlink($tmp);
    http_response_code(500);
    echo json_encode(["ok" => false, "error" => "The delete request was not saved."]);
    exit;
}

$deadline = microtime(true) + 20;
while (microtime(true) < $deadline) {
    $raw = @file_get_contents($status);
    $parsed = is_string($raw) ? json_decode($raw, true) : null;
    if (is_array($parsed) && ($parsed["id"] ?? "") === $id) {
        echo json_encode($parsed);
        exit;
    }
    usleep(200000);
}

http_response_code(504);
echo json_encode(["ok" => false, "error" => "The logger service did not finish the delete."]);
