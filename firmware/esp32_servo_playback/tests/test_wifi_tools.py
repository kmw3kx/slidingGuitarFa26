"""Exercise the real PowerShell client against a loopback-only ESP32 simulator."""
import json
import socket
import struct
import subprocess
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
POWERSHELL = 'C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe'

class WifiTools(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='servo-wifi-test-')
        self.folder=Path(self.temp.name)
        self.image=bytearray(1024)
        self.image[0]=0xe9
        struct.pack_into('<I',self.image,32,0xabcd5432)
        self.version='1.0.28-servo'
        self.image[48:48+len(self.version)]=self.version.encode()
        self.image[80:89]=b'esp32_ota'
        self.image[176:208]=bytes(range(32))
        self.expected_hash=bytes(range(32)).hex()
        self.image_path=self.folder/'esp32_ota.bin';self.image_path.write_bytes(self.image)
        self.posts=[];self.headers=[];self.reject=False;self.drop=False;self.legacy=False;self.readonly=False;self.owned=False;self.reject_claim=False
        self.info={'upload_supported':True,'project':'esp32_ota','version':'1.0.27-servo','elf_sha256':'f'*64,'max_bytes':2000000}
        self.servo={'available':False,'error':264,'error_name':'ESP_ERR_INVALID_RESPONSE','error_stage':'PCA sleep register'}
        owner=self
        class Handler(BaseHTTPRequestHandler):
            def log_message(self,*args): pass
            def send(self,data,status=200):
                body=(data if isinstance(data,str) else json.dumps(data)).encode()
                self.send_response(status);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
            def do_GET(self):
                if self.path=='/version':self.send(owner.info['version'])
                elif self.path=='/firmware/info':
                    if owner.legacy:self.send('Not found',404)
                    else:self.send(dict(owner.info,upload_supported=not owner.readonly))
                elif self.path=='/strum/state':self.send(owner.servo)
                elif self.path=='/strum/settings':self.send({'travel_min_us':650,'travel_max_us':2350})
                elif self.path=='/motor/state':self.send({'running':False,'faulted':True,'encoder_ok':False})
                elif self.path=='/network/state':self.send({'station_connected':True,'diagnostic_url':'http://127.0.0.1:8081'})
                else:self.send('Not found',404)
            def do_POST(self):
                owner.posts.append(self.path);owner.headers.append(dict(self.headers))
                if self.path=='/motor/stop':owner.owned=False;self.send('OK');return
                if self.path=='/access/session':self.send({'token':'a'*32});return
                if self.path=='/access/claim':
                    if self.headers.get('X-Control-Token')!='a'*32 or owner.reject_claim:self.send({'owns_control':False},409);return
                    owner.owned=True;self.send({'owns_control':True});return
                if self.path=='/servo/retry':owner.servo={'available':True,'error':0};self.send('OK');return
                if self.path!='/firmware/update':self.send('Not found',404);return
                if owner.info.get('control_session_required') and (not owner.owned or self.headers.get('X-Control-Token')!='a'*32):self.send('Control required',403);return
                uploaded=self.rfile.read(int(self.headers['Content-Length']))
                if uploaded!=owner.image:self.send('Wrong payload',400);return
                if owner.reject:self.send('Image validation failed; retained existing firmware.',500);return
                owner.info.update(version=owner.version,elf_sha256=owner.expected_hash)
                if owner.drop:
                    self.close_connection=True
                    self.connection.shutdown(socket.SHUT_RDWR);self.connection.close();return
                self.send({'installed':True,'version':owner.version,'elf_sha256':owner.expected_hash})
        self.server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
        self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
    def tearDown(self):
        self.server.shutdown();self.server.server_close();self.thread.join();self.temp.cleanup()
    def run_client(self,*args):
        return subprocess.run([POWERSHELL,'-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',str(ROOT/'tools/Update-ESP32.ps1'),'-Address',f'http://127.0.0.1:{self.server.server_port}','-ReportDirectory',str(self.folder/'reports'),*args],capture_output=True,text=True,timeout=35,creationflags=subprocess.CREATE_NO_WINDOW)
    def test_update_and_verify_exact_build(self):
        result=self.run_client('-Image',str(self.image_path))
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertIn('Verified running 1.0.28-servo',result.stdout)
        self.assertEqual(self.posts,['/firmware/update'])
        self.assertEqual(self.headers[0]['X-Expected-Version'],'1.0.27-servo')
        self.assertEqual(self.headers[0]['Content-Type'],'application/octet-stream')
        self.assertTrue((self.folder/'reports/latest.json').exists())
    def test_campus_upload_acquires_control(self):
        self.info['control_session_required']=True
        result=self.run_client('-Image',str(self.image_path))
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertEqual(self.posts,['/motor/stop','/access/session','/access/claim','/firmware/update'])
        self.assertEqual(self.headers[-1]['X-Control-Token'],'a'*32)
    def test_failed_claim_never_uploads(self):
        self.info['control_session_required']=True;self.reject_claim=True
        result=self.run_client('-Image',str(self.image_path))
        self.assertNotEqual(result.returncode,0);self.assertNotIn('/firmware/update',self.posts)
    def test_lost_response_verifies_without_resending(self):
        self.drop=True
        result=self.run_client('-Image',str(self.image_path))
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertEqual(self.posts,['/firmware/update'])
        self.assertIn('Verified running',result.stdout)
    def test_same_build_does_not_upload(self):
        self.info.update(version=self.version,elf_sha256=self.expected_hash)
        result=self.run_client('-Image',str(self.image_path))
        self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertEqual(self.posts,[])
        self.assertIn('Already running the exact',result.stdout)
    def test_diagnostics_work_on_legacy_firmware(self):
        self.legacy=True
        result=self.run_client('-Diagnose')
        self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertEqual(self.posts,[])
        self.assertIn('error 264',result.stdout)
        report=json.loads((self.folder/'reports/latest.json').read_text())
        self.assertEqual(report['servo']['error'],264);self.assertIn('request_error',report['firmware'])
    def test_explicit_retry_only(self):
        result=self.run_client('-Diagnose','-RetryServo')
        self.assertEqual(result.returncode,0,result.stdout+result.stderr);self.assertEqual(self.posts,['/servo/retry'])
    def test_readonly_interface_cannot_upload(self):
        self.readonly=True;result=self.run_client('-Image',str(self.image_path))
        self.assertNotEqual(result.returncode,0);self.assertEqual(self.posts,[])
    def test_rejected_upload_is_not_retried(self):
        self.reject=True;result=self.run_client('-Image',str(self.image_path))
        self.assertNotEqual(result.returncode,0);self.assertEqual(self.posts,['/firmware/update'])
        self.assertIn('Upload rejected',result.stderr);self.assertEqual(self.info['version'],'1.0.27-servo')
    def test_bad_application_file_rejected_before_upload(self):
        self.image_path.write_bytes(b'not firmware')
        result=self.run_client('-Image',str(self.image_path))
        self.assertNotEqual(result.returncode,0);self.assertEqual(self.posts,[])
    def test_network_separation_contract(self):
        source=(ROOT/'main/web/web_server.c').read_text()+(ROOT/'main/station_example_main.c').read_text()
        diagnostics=source.split('void start_diagnostics_server(void)\n{',1)[1].split('esp_err_t prepare_wifi_upload',1)[0]
        self.assertIn('config.if_name=&diagnostics_interface',diagnostics)
        self.assertNotIn('HTTP_POST',diagnostics);self.assertNotIn('firmware_upload_register',diagnostics)
        self.assertIn('config.if_name = &setup_interface',source)
        self.assertIn('WIFI_MODE_APSTA',source)
        self.assertIn('.max_connection = 2',source)
        setup=source.split('static void start_setup_wifi(void)',1)[1].split('void app_main',1)[0]
        self.assertLess(setup.index('esp_wifi_start()'),setup.index('wifi_prepare_http_interfaces('))
        self.assertNotIn('esp_netif_get_netif_impl_name(',setup)
        self.assertIn('xEventGroupSetBits(s_wifi_event_group, WIFI_AP_STARTED_BIT)',source)
        self.assertIn('xEventGroupSetBits(s_wifi_event_group, WIFI_STA_STARTED_BIT)',source)

if __name__=='__main__': unittest.main(verbosity=2)
