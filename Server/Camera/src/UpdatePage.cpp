#include "UpdatePage.h"
#include <Update.h>
#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_ota_ops.h>

static const char pageStart[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Luke update</title><style>
body{font:1rem/1.5 system-ui,sans-serif;max-width:26rem;margin:2rem auto;padding:0 1rem;background:#1a1a1a;color:#eee}
label{display:block;margin:1rem 0}input,button,progress{box-sizing:border-box;width:100%;font:inherit;margin-top:.25rem}
input,button{padding:.6rem;border:1px solid #555;border-radius:8px;background:#2a2a2a;color:inherit}
button{background:#f60;border:0;color:#fff;font-weight:700}button:disabled{background:#555}progress{height:1.2rem}
</style></head><body><h1>Update</h1><form id="form">
<label>Firmware file (firmware.bin)<input id="file" type="file" accept=".bin" required></label>
<label id="label">Update password<input id="password" type="password" minlength="8" maxlength="64" required></label>
<button id="button">Update</button></form><p><progress id="bar" max="1" value="0" hidden></progress></p>
<p id="text" role="status"></p><script>
const at=id=>document.getElementById(id),megabytes=size=>(size/1e6).toFixed(2)+' MB',say=text=>{at('text').textContent=text};
)HTML";
static const char pageEnd[] = R"HTML(
if(isNew)at('label').firstChild.data='Choose an update password, at least 8 characters. It is asked for from now on.';
at('file').onchange=()=>{const file=at('file').files[0];say(file?megabytes(file.size)+' of at most '+megabytes(most):'')};
const send=(size,body)=>new Promise((done,failed)=>{const request=new XMLHttpRequest();request.open('POST','/update');
request.setRequestHeader('X-Update-Password',encodeURIComponent(at('password').value));request.setRequestHeader('X-Update-Size',size);
request.setRequestHeader('Content-Type','application/octet-stream');
request.upload.onprogress=event=>{if(!body)return;at('bar').value=event.loaded/size;
say(event.loaded<size?megabytes(event.loaded)+' of '+megabytes(size):'Checking the file...')};
request.onload=()=>{let answer={};try{answer=JSON.parse(request.responseText)}catch{}
request.status===200?done(answer.message):failed(answer.error||'Error '+request.status)};
request.onerror=()=>failed('The connection was lost. The old firmware is still there, try again.');request.send(body)});
at('form').onsubmit=async event=>{event.preventDefault();const file=at('file').files[0];at('button').disabled=true;
try{await send(file.size,null);at('bar').hidden=false;say(await send(file.size,file));
for(let tries=0;tries<60;tries++){await new Promise(next=>setTimeout(next,2000));
try{if((await fetch('/update',{cache:'no-store',signal:AbortSignal.timeout(1500)})).ok&&tries){say('Updated, it answers again.');return}}catch{}}
say('It does not answer yet. Look at it.')}catch(reason){at('bar').hidden=true;say(reason)}finally{at('button').disabled=false}};
</script></body></html>)HTML";

static void sendText(AsyncWebServerRequest *request, int code, const String &text)
{
	request->send(code, "application/json", String(code == 200 ? "{\"message\":\"" : "{\"error\":\"") + text + "\"}");
}

static String storedPassword()
{
	Preferences preferences;
	preferences.begin("update", true);
	const String password = preferences.isKey("password") ? preferences.getString("password", "") : String("");
	preferences.end();
	return password;
}

static String header(AsyncWebServerRequest *request, const char *name)
{
	return request->hasHeader(name) ? request->getHeader(name)->value() : String("");
}

static size_t mostBytes()
{
	const esp_partition_t *partition = esp_ota_get_next_update_partition(nullptr);
	return partition ? partition->size : 0;
}

void UpdatePage::begin(AsyncWebServer &server, Check refuse, std::function<void()> brokenOff)
{
	_refuse = refuse;
	_brokenOff = brokenOff;
	server.on("/update", HTTP_GET, [this](AsyncWebServerRequest *request) { sendPage(request); });
	server.on("/update", HTTP_POST, [this](AsyncWebServerRequest *request) { finish(request); }, nullptr,
		[this](AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
		{ receive(request, data, length, index, total); });
}

void UpdatePage::sendPage(AsyncWebServerRequest *request)
{
	request->send(200, "text/html", String(pageStart) + "const most=" + String(unsigned(mostBytes())) +
		",isNew=" + (storedPassword().length() ? "false" : "true") + ";" + pageEnd);
}

UpdatePage::Answer UpdatePage::checkRequest(AsyncWebServerRequest *request, size_t size)
{
	if (_wrongPasswords >= 5 && millis() - _lastWrong < 10000)
		return {429, "Too many wrong passwords, wait 10 seconds"};
	const String given = header(request, "X-Update-Password"), stored = storedPassword();
	if (stored.length() ? given != stored.c_str() : given.length() < 8)
		return {401, stored.length() ? "Wrong update password" : "The new update password needs at least 8 characters"};
	if (_upload || _restartAt.load() || Update.isRunning()) return {409, "Another update is running"};
	if (!size) return {400, "Send the file as application/octet-stream"};
	if (size > mostBytes())
		return {413, String("The file is too large, at most ") + String(unsigned(mostBytes())) + " bytes fit"};
	const char *reason = _refuse ? _refuse(false) : nullptr;
	return reason ? Answer{409, reason} : Answer{0, ""};
}

void UpdatePage::receive(
	AsyncWebServerRequest *request, uint8_t *data, size_t length, size_t index, size_t total)
{
	if (!index && !checkRequest(request, total).code)
	{
		_upload = request;
		_size = total;
		_failure = {0, ""};
		request->onDisconnect(
			[this, request]()
			{
				if (_upload == request) breakOff();
			});
	}
	if (_upload != request || _failure.code) return;
	// The first bytes tell what the file is. Nothing is stopped or written before they are all there.
	size_t used = 0;
	if (index < HeadLength)
	{
		used = std::min(length, HeadLength - index);
		memcpy(_head + index, data, used);
		if (index + used < HeadLength) return;
		start();
		write(_head, HeadLength);
	}
	write(data + used, length - used);
}

void UpdatePage::start()
{
	const auto *image = reinterpret_cast<const esp_image_header_t *>(_head);
	uint32_t program;
	memcpy(&program, _head + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t), sizeof(program));
	if (image->magic != ESP_IMAGE_HEADER_MAGIC || program != ESP_APP_DESC_MAGIC_WORD)
		_failure = {400, "This file is not a firmware. Take firmware.bin"};
	else if (image->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID)
		_failure = {400, "This firmware is for another controller"};
	else if (const char *reason = _refuse ? _refuse(true) : nullptr)
		_failure = {409, reason};
	else if (!(_writing = Update.begin(_size)))
		_failure = {500, Update.errorString()};
}

void UpdatePage::write(uint8_t *data, size_t length)
{
	if (!_failure.code && length && Update.write(data, length) != length) _failure = {500, Update.errorString()};
}

void UpdatePage::finish(AsyncWebServerRequest *request)
{
	if (_upload != request)
	{
		const size_t size = request->contentLength();
		const Answer answer = checkRequest(request, size ? size : strtoul(header(request, "X-Update-Size").c_str(), nullptr, 10));
		if (answer.code == 401)
		{
			_wrongPasswords = millis() - _lastWrong < 10000 ? _wrongPasswords + 1 : 1;
			_lastWrong = millis();
		}
		if (!answer.code && size) return sendText(request, 409, "Something was in the way when the file came, try again");
		return sendText(request, answer.code ? answer.code : 200, answer.code ? answer.text : String("Ready"));
	}
	if (!_failure.code && !_writing) _failure = {400, "This file is not a firmware. Take firmware.bin"};
	// end() reads everything back and compares it with the checksum in the file.
	if (!_failure.code && !Update.end()) _failure = {500, Update.errorString()};
	if (_failure.code)
	{
		const Answer failure = _failure;
		breakOff();
		return sendText(request, failure.code, failure.text);
	}
	if (!storedPassword().length())
	{
		Preferences preferences;
		preferences.begin("update", false);
		preferences.putString("password", header(request, "X-Update-Password"));
		preferences.end();
	}
	_upload = nullptr;
	_writing = false;
	_wrongPasswords = 0;
	_restartAt.store(millis() + 1000);
	sendText(request, 200, "Done, it starts again now");
}

void UpdatePage::breakOff()
{
	_upload = nullptr;
	if (_writing) Update.abort();
	_writing = false;
	if (_brokenOff) _brokenOff();
}

void UpdatePage::loop(bool readSerial)
{
	const uint32_t restartAt = _restartAt.load();
	if (restartAt && int32_t(millis() - restartAt) >= 0) ESP.restart();
	while (readSerial && Serial.available())
	{
		const char letter = Serial.read();
		if (letter == '\n')
		{
			command(_line);
			_line = "";
		}
		else if (letter != '\r' && _line.length() < 80)
			_line += letter;
	}
}

bool UpdatePage::command(const String &line)
{
	if (line != "clear update password") return false;
	Preferences preferences;
	preferences.begin("update", false);
	preferences.remove("password");
	preferences.end();
	Serial.println("Update password cleared, the next update sets a new one");
	return true;
}
