import { defineWebSocketHandler } from 'h3'
import WebSocket from 'ws'

interface ProxyContext {
  jobId: string
  token: string
  upstream?: WebSocket
}

function cookieToken(request: { url: string; headers: Headers }): string {
  const cookies = request.headers.get('cookie') || ''
  for (const part of cookies.split(';')) {
    const separator = part.indexOf('=')
    if (separator < 0 || part.slice(0, separator).trim() !== 'bd_access') continue
    try {
      return decodeURIComponent(part.slice(separator + 1).trim())
    } catch {
      return part.slice(separator + 1).trim()
    }
  }
  return ''
}

export default defineWebSocketHandler({
  upgrade(request) {
    const url = new URL(request.url)
    const jobId = url.searchParams.get('jobId') || ''
    const token = cookieToken(request)
    const origin = request.headers.get('origin')
    if (origin && origin !== url.origin) throw new Response('Cross-origin socket connections are not allowed.', { status: 403 })
    if (!/^[a-f0-9]{32,64}$/i.test(jobId) || !token) throw new Response('Unauthorized', { status: 401 })
    request.context.jobId = jobId
    request.context.token = token
  },

  open(peer) {
    const context = peer.context as unknown as ProxyContext
    const config = useRuntimeConfig()
    const base = String(config.reconciliationApiBaseUrl || config.ledgerApiBaseUrl || config.authApiBaseUrl || '').replace(/\/$/, '')
    if (!base) {
      peer.close(1011, 'Reconciliation API is not configured')
      return
    }
    const upstreamUrl = new URL(base)
    upstreamUrl.protocol = upstreamUrl.protocol === 'https:' ? 'wss:' : 'ws:'
    upstreamUrl.pathname = '/api/v1/ledger/reconciliation/socket'
    upstreamUrl.search = `?jobId=${encodeURIComponent(context.jobId)}&access_token=${encodeURIComponent(context.token)}`
    const upstream = new WebSocket(upstreamUrl)
    context.upstream = upstream
    upstream.on('message', data => {
      try { peer.send(data.toString()) } catch { /* The browser may have disconnected. */ }
    })
    upstream.on('error', () => {
      try { peer.close(1011, 'Reconciliation progress service unavailable') } catch { /* already closed */ }
    })
    upstream.on('close', (code, reason) => {
      try { peer.close(code === 1006 ? 1011 : code, reason.toString()) } catch { /* already closed */ }
    })
  },

  message(peer, message) {
    const upstream = (peer.context as unknown as ProxyContext).upstream
    if (upstream?.readyState === WebSocket.OPEN) upstream.send(message.text())
  },

  close(peer) {
    const upstream = (peer.context as unknown as ProxyContext).upstream
    if (upstream && upstream.readyState < WebSocket.CLOSING) upstream.close()
  },

  error(peer) {
    const upstream = (peer.context as unknown as ProxyContext).upstream
    if (upstream && upstream.readyState < WebSocket.CLOSING) upstream.close()
  },
})
