#!/usr/bin/env python3
"""One-shot host-only Wiki credential diagnostic; never prints response bodies."""
import http.cookiejar
import json
import os
import ssl
import time
import urllib.error
import urllib.parse
import urllib.request

URL = "https://wiki.guildwars2.com/api.php"
MAX_BYTES = 2 * 1024 * 1024
USER_AGENT = "AlterEgo-WikiSeed/1.0 (+https://github.com/abeachco-git/alter_ego)"


class StopRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def main():
    username = os.environ.pop("AE_WIKI_BOT_USERNAME", "")
    password = os.environ.pop("AE_WIKI_BOT_PASSWORD", "")
    if not username or not password:
        print("Credential presence: missing one or both secrets")
        return 1
    print("Credential presence: both secrets supplied", flush=True)
    if "@" not in username:
        print("Bot username format: missing @ separator")
        return 1
    cookies = http.cookiejar.CookieJar()
    session = urllib.request.build_opener(
        urllib.request.ProxyHandler({}), StopRedirect(),
        urllib.request.HTTPSHandler(context=ssl.create_default_context()),
        urllib.request.HTTPCookieProcessor(cookies),
    )
    stage = "login token"
    requests = 0

    def request(params, post=False):
        nonlocal requests
        if requests >= 3:
            raise ValueError("request ceiling")
        if requests:
            time.sleep(2)
        requests += 1
        data = urllib.parse.urlencode(dict(params, format="json")).encode("ascii")
        req = urllib.request.Request(
            URL if post else URL + "?" + data.decode("ascii"),
            data=data if post else None,
            headers={"User-Agent": USER_AGENT, "Accept": "application/json"},
        )
        with session.open(req, timeout=20) as response:
            print(f"{stage}: HTTP {response.status}", flush=True)
            if response.status != 200 or response.headers.get("Retry-After"):
                raise ValueError("source stop")
            body = response.read(MAX_BYTES + 1)
        if len(body) > MAX_BYTES:
            raise ValueError("response ceiling")
        result = json.loads(body)
        if not isinstance(result, dict) or any(k in result for k in ("error", "errors", "warnings")):
            raise ValueError("API rejection")
        return result

    try:
        token = request({"action": "query", "meta": "tokens", "type": "login"})["query"]["tokens"]["logintoken"]
        if not isinstance(token, str) or not token or len(token) > 4096:
            raise ValueError("invalid token")
        stage = "bot login"
        result = request({"action": "login", "lgname": username, "lgpassword": password, "lgtoken": token}, post=True)
        if result["login"]["result"] != "Success":
            print("Bot login: rejected by MediaWiki (details withheld)")
            return 1
        print("Bot login: accepted", flush=True)
        stage = "authenticated read"
        info = request({"action": "query", "assert": "user", "meta": "userinfo"})["query"]["userinfo"]
        if "anon" in info or not isinstance(info.get("id"), int) or info["id"] <= 0:
            raise ValueError("anonymous session")
        print("Authenticated API read: verified non-anonymous session", flush=True)
        return 0
    except urllib.error.HTTPError as exc:
        print(f"{stage}: stopped on HTTP {exc.code}", flush=True)
    except (Exception, KeyboardInterrupt):
        # No raw exception, server message, request URL, cookies or token in logs.
        print(f"{stage}: stopped on transport, response or API validation failure", flush=True)
    finally:
        cookies.clear()
        print(f"Requests attempted: {requests}", flush=True)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
