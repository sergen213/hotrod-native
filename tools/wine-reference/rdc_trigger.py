# qrenderdoc --python script: trigger one capture in every RenderDoc-hooked Vulkan process on localhost.
# Run headless: QT_QPA_PLATFORM=offscreen qrenderdoc --python rdc_trigger.py
# Env: RDC_FRAMES (frames per trigger, default 1), RDC_OUT (text file listing the captures written).
import os, sys, time
import renderdoc as rd

out = open(os.environ.get('RDC_OUT', '/tmp/rdc_trigger.txt'), 'a')
nframes = int(os.environ.get('RDC_FRAMES', '1'))
ident = 0
found = []
while True:
    ident = rd.EnumerateRemoteTargets('localhost', ident)
    if ident == 0:
        break
    tc = rd.CreateTargetControl('localhost', ident, 'hr-wine-reference', True)
    if tc is None:
        continue
    api = tc.GetAPI()
    out.write(f'target {ident} pid={tc.GetPID()} target={tc.GetTarget()} api={api}\n')
    if api:
        tc.TriggerCapture(nframes)
        t0 = time.time()
        while time.time() - t0 < 20:
            msg = tc.ReceiveMessage(None)
            if msg.type == rd.TargetControlMessageType.NewCapture:
                out.write(f'  capture {msg.newCapture.path} frame={msg.newCapture.frameNumber}\n')
                found.append(msg.newCapture.path)
                break
    tc.Shutdown()
out.write(f'done {len(found)}\n')
out.close()
os._exit(0)
