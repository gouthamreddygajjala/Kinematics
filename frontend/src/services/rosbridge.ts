import type { ConnectionStatus } from '../types/ros';

type TopicCallback = (msg: any) => void;

export class RosbridgeClient {
  private ws: WebSocket | null = null;
  private url: string;
  private status: ConnectionStatus = 'disconnected';
  private statusListeners = new Set<(status: ConnectionStatus) => void>();
  private subscribers = new Map<string, { type: string; callbacks: Set<TopicCallback> }>();
  private reconnectTimer: number | null = null;

  constructor(url = 'ws://localhost:9090') {
    this.url = url;
  }

  public getStatus(): ConnectionStatus {
    return this.status;
  }

  public onStatusChange(cb: (s: ConnectionStatus) => void): () => void {
    this.statusListeners.add(cb);
    cb(this.status);
    return () => this.statusListeners.delete(cb);
  }

  private setStatus(s: ConnectionStatus): void {
    this.status = s;
    this.statusListeners.forEach((cb) => cb(s));
  }

  public connect(url?: string): void {
    if (url) this.url = url;
    if (this.ws && (this.ws.readyState === WebSocket.OPEN || this.ws.readyState === WebSocket.CONNECTING)) {
      return;
    }
    this.setStatus('connecting');
    try {
      this.ws = new WebSocket(this.url);
    } catch {
      this.scheduleReconnect();
      return;
    }

    this.ws.onopen = () => {
      this.setStatus('connected');
      // Re-subscribe all active topics
      this.subscribers.forEach((entry, topic) => {
        this.send({ op: 'subscribe', topic, type: entry.type });
      });
    };

    this.ws.onmessage = (ev) => {
      try {
        const pkt = JSON.parse(ev.data);
        if (pkt.op === 'publish' && pkt.topic) {
          const entry = this.subscribers.get(pkt.topic);
          if (entry) {
            entry.callbacks.forEach((cb) => cb(pkt.msg));
          }
        }
      } catch {
        // Ignore malformed packets
      }
    };

    this.ws.onclose = () => {
      this.setStatus('disconnected');
      this.scheduleReconnect();
    };

    this.ws.onerror = () => {
      this.ws?.close();
    };
  }

  private scheduleReconnect(): void {
    if (this.reconnectTimer !== null) return;
    this.reconnectTimer = window.setTimeout(() => {
      this.reconnectTimer = null;
      this.connect();
    }, 2000);
  }

  public disconnect(): void {
    if (this.reconnectTimer !== null) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
    this.ws?.close();
    this.ws = null;
    this.setStatus('disconnected');
  }

  public subscribe(topic: string, type: string, cb: TopicCallback): () => void {
    let entry = this.subscribers.get(topic);
    if (!entry) {
      entry = { type, callbacks: new Set() };
      this.subscribers.set(topic, entry);
      if (this.ws?.readyState === WebSocket.OPEN) {
        this.send({ op: 'subscribe', topic, type });
      }
    }
    entry.callbacks.add(cb);
    return () => {
      entry?.callbacks.delete(cb);
      if (entry && entry.callbacks.size === 0) {
        this.subscribers.delete(topic);
        if (this.ws?.readyState === WebSocket.OPEN) {
          this.send({ op: 'unsubscribe', topic });
        }
      }
    };
  }

  public publish(topic: string, type: string, msg: Record<string, any>): void {
    if (this.ws?.readyState !== WebSocket.OPEN) return;
    this.send({ op: 'publish', topic, type, msg });
  }

  private send(payload: Record<string, any>): void {
    if (this.ws?.readyState === WebSocket.OPEN) {
      this.ws.send(JSON.stringify(payload));
    }
  }
}
