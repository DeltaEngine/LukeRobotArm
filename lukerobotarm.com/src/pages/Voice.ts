import html from './Voice.html?raw';
import { isConnected, mountConnectionPanel, sendCommand, sendVoice, log } from '../robot';
import { callStrict, initStrict, isStrictReady } from '../strictBridge.ts';
import { loadPage } from './loadPage';

export default function Voice() {
  if (!isStrictReady()) void initStrict();
  const container = loadPage(html, 'page voice-page');

  const cleanup = mountConnectionPanel(container.querySelector('#voiceConnect') as HTMLElement);
  const statusEl = container.querySelector('#voiceStatus') as HTMLElement;
  const transcriptEl = container.querySelector('#voiceTranscript') as HTMLElement;

  const SpeechRecognition =
    (window as any).webkitSpeechRecognition || (window as any).SpeechRecognition;

  let recognition: any = null;
  let listening = false;

  function setVoiceStatus(text: string, active = false) {
    statusEl.textContent = text;
    statusEl.classList.toggle('active', active);
  }

  function startListening() {
    if (!SpeechRecognition) {
      setVoiceStatus('Speech recognition is not supported in this browser.');
      log('Speech recognition not supported.');
      return;
    }
    if (!isConnected()) {
      setVoiceStatus('Not connected — connect to Luke first (commands still show locally).');
    }

    if (recognition) {
      try {
        recognition.stop();
      } catch {
        /* ignore */
      }
    }

    recognition = new SpeechRecognition();
    recognition.lang = 'en-US';
    recognition.continuous = true;
    recognition.interimResults = true;

    recognition.onstart = () => {
      listening = true;
      setVoiceStatus('Listening…', true);
    };

    recognition.onresult = (event: any) => {
      const results: Array<{ transcript: string; isFinal: boolean }> = [];
      for (let i = event.resultIndex; i < event.results.length; i++) {
        results.push({
          transcript: event.results[i][0].transcript,
          isFinal: Boolean(event.results[i].isFinal),
        });
      }
      const parsed = callStrict<{ interim: string; hasInterim: boolean; command: string; hasFinal: boolean }>({
        op: 'voiceCommand',
        results,
      });
      if (parsed.hasInterim) transcriptEl.textContent = parsed.interim;
      if (parsed.hasFinal) {
        transcriptEl.textContent = parsed.command;
        log('Voice: ' + parsed.command);
        sendVoice(parsed.command);
      }
    };

    recognition.onerror = (e: any) => {
      setVoiceStatus('Speech error: ' + (e.error || 'unknown'));
      log('Speech error: ' + e.error);
      listening = false;
    };

    recognition.onend = () => {
      if (listening) {
        try {
          recognition.start();
        } catch {
          listening = false;
          setVoiceStatus('Stopped');
        }
      } else {
        setVoiceStatus('Stopped');
      }
    };

    try {
      recognition.start();
    } catch (err) {
      setVoiceStatus('Could not start microphone');
      log(String(err));
    }
  }

  function stopListening() {
    listening = false;
    try {
      recognition?.stop();
    } catch {
      /* ignore */
    }
    setVoiceStatus('Stopped');
  }

  container.querySelector('#startVoiceBtn')?.addEventListener('click', startListening);
  container.querySelector('#stopVoiceBtn')?.addEventListener('click', stopListening);
  // A phrase moves the arm from this page, and a spoken "stop" is not heard in every room.
  container.querySelector('#stopRobotBtn')?.addEventListener('click', () => sendCommand('stop'));

  (container as any)._cleanup = () => {
    stopListening();
    cleanup();
  };

  return container;
}
