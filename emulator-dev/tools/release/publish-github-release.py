#!/usr/bin/env python3
"""Publish a GitHub release for this project and upload one asset.

Why this script exists
----------------------
`gh` is not usable on this machine (unauthenticated) and the GitHub MCP cannot
create releases, so releases are created through the REST API with the git
credential.  The one thing that is easy to get wrong is the **asset upload**:
`uploads.github.com` stores the **raw request body** as the asset, it does not
unwrap a `multipart/form-data` body.  `curl -F "file=@x.zip"` therefore stores
the multipart envelope together with the file (the boundary line, the
Content-Disposition header and the closing boundary), which makes the published
zip a few hundred bytes larger than the local one and breaks its sha256.

This script always sends the raw bytes and then verifies the round trip by
downloading the published asset and comparing the sha256.

Usage
-----
    python -I publish-github-release.py --tag v0.1.0-alpha11 \
        --zip path/to/minecraft-apk-windows-v0.1.0-alpha11.zip \
        --body path/to/release-body.md \
        --name "v0.1.0-alpha11 (...)"

The token is taken from the environment variable ``GITHUB_TOKEN``; if that is
not set it is read from the git credential helper (``git credential fill``).
Nothing is ever written to disk and the token is never printed.
"""

import argparse
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import urllib.error
import urllib.request

DEFAULT_OWNER = "ChuuniKingdom"
DEFAULT_REPO = "Minecraft-APK-Windows"


def get_token():
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        return token.strip()
    git = shutil.which("git")
    if not git:
        sys.exit("no GITHUB_TOKEN in the environment and no git on PATH")
    request = "protocol=https\nhost=github.com\n\n"
    proc = subprocess.run(
        [git, "credential", "fill"],
        input=request,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        universal_newlines=True,
    )
    for line in proc.stdout.splitlines():
        if line.startswith("password="):
            return line[len("password="):].strip()
    sys.exit("could not read a token from git credential fill")


class _RedirectWithoutToken(urllib.request.HTTPRedirectHandler):
    """Do not hand the API token to the CDN host an asset download redirects to."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        new = urllib.request.HTTPRedirectHandler.redirect_request(
            self, req, fp, code, msg, headers, newurl
        )
        if new is not None:
            new.remove_header("Authorization")
        return new


class GitHub:
    def __init__(self, token, owner, repo):
        self.token = token
        self.owner = owner
        self.repo = repo
        self.opener = urllib.request.build_opener(_RedirectWithoutToken)
        self.headers = {
            "Authorization": "Bearer " + token,
            "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2022-11-28",
            "User-Agent": "minecraft-apk-windows-release-tool",
        }

    def request(self, method, url, data=None, extra_headers=None):
        headers = dict(self.headers)
        if extra_headers:
            headers.update(extra_headers)
        req = urllib.request.Request(url, data=data, headers=headers, method=method)
        try:
            with self.opener.open(req) as resp:
                return resp.status, resp.read()
        except urllib.error.HTTPError as err:
            return err.code, err.read()

    def api(self, method, path, data=None, extra_headers=None):
        url = "https://api.github.com/repos/%s/%s%s" % (self.owner, self.repo, path)
        status, payload = self.request(method, url, data=data, extra_headers=extra_headers)
        if status >= 400:
            sys.exit("API %s %s failed: HTTP %d\n%s" % (method, path, status, payload[:600]))
        return payload

    def find_release_by_tag(self, tag):
        # A first-time publish legitimately gets HTTP 404 here (no release for
        # the tag yet), so this lookup must not go through api(), which exits
        # on any status >= 400.  Any non-200 means "no existing release".
        status, payload = self.request(
            "GET",
            "https://api.github.com/repos/%s/%s/releases/tags/%s"
            % (self.owner, self.repo, tag),
        )
        if status != 200:
            return None
        try:
            return json.loads(payload.decode("utf-8"))
        except ValueError:
            return None

    def delete_asset(self, asset_id):
        status, _ = self.request(
            "DELETE",
            "https://api.github.com/repos/%s/%s/releases/assets/%d" % (self.owner, self.repo, asset_id),
        )
        return status

    def upload_asset(self, release_id, name, blob, content_type):
        url = (
            "https://uploads.github.com/repos/%s/%s/releases/%d/assets?name=%s"
            % (self.owner, self.repo, release_id, name)
        )
        # raw body, no multipart envelope
        status, payload = self.request(
            "POST", url, data=blob, extra_headers={"Content-Type": content_type}
        )
        if status >= 400:
            sys.exit("asset upload failed: HTTP %d\n%s" % (status, payload[:600]))
        return json.loads(payload.decode("utf-8"))

    def download_asset(self, asset_id):
        url = "https://api.github.com/repos/%s/%s/releases/assets/%d" % (self.owner, self.repo, asset_id)
        status, payload = self.request(
            "GET", url, extra_headers={"Accept": "application/octet-stream"}
        )
        if status >= 400:
            sys.exit("asset download failed: HTTP %d\n%s" % (status, payload[:600]))
        return payload


def sha256(blob):
    return hashlib.sha256(blob).hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--tag", required=True)
    parser.add_argument("--zip", required=True)
    parser.add_argument("--body", required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--asset-name", default=None)
    parser.add_argument("--target-commitish", default=None,
                        help="commit sha the tag should point at (§884 process: tag == asset build base)")
    parser.add_argument("--owner", default=DEFAULT_OWNER)
    parser.add_argument("--repo", default=DEFAULT_REPO)
    parser.add_argument("--prerelease", default="true")
    parser.add_argument("--draft", default="false")
    parser.add_argument("--skip-create", action="store_true",
                        help="reuse the release that already exists for the tag")
    args = parser.parse_args()

    with io.open(args.zip, "rb") as f:
        blob = f.read()
    with io.open(args.body, "r", encoding="utf-8") as f:
        body = f.read()

    asset_name = args.asset_name or os.path.basename(args.zip)
    local_sha = sha256(blob)
    print("local zip: %d bytes, sha256 %s" % (len(blob), local_sha))

    gh = GitHub(get_token(), args.owner, args.repo)

    release = gh.find_release_by_tag(args.tag)
    if release is None:
        if args.skip_create:
            sys.exit("no release for tag %s" % args.tag)
        payload_dict = {
            "tag_name": args.tag,
            "name": args.name,
            "body": body,
            "prerelease": args.prerelease.lower() == "true",
            "draft": args.draft.lower() == "true",
        }
        if args.target_commitish:
            payload_dict["target_commitish"] = args.target_commitish
        payload = json.dumps(payload_dict, ensure_ascii=False).encode("utf-8")
        created = json.loads(
            gh.api("POST", "/releases", data=payload,
                   extra_headers={"Content-Type": "application/json"}).decode("utf-8")
        )
        release = created
        print("created release %d" % release["id"])
    else:
        print("reusing release %d" % release["id"])
        # keep the published name and body in sync with the files we were given
        patch = json.dumps({"name": args.name, "body": body}, ensure_ascii=False).encode("utf-8")
        updated = json.loads(
            gh.api("PATCH", "/releases/%d" % release["id"], data=patch,
                   extra_headers={"Content-Type": "application/json"}).decode("utf-8")
        )
        release = updated
        print("updated the release name and body")

    # drop a stale asset with the same name (GitHub refuses duplicates)
    for asset in release.get("assets", []):
        if asset.get("name") == asset_name:
            print("deleting stale asset %d (%s)" % (asset["id"], asset["name"]))
            gh.delete_asset(asset["id"])

    uploaded = gh.upload_asset(release["id"], asset_name, blob, "application/zip")
    print("uploaded asset %d (%s) %d bytes" % (uploaded["id"], uploaded["name"], uploaded["size"]))

    # round trip check: the published bytes must be the local bytes
    fetched = gh.download_asset(uploaded["id"])
    if sha256(fetched) != local_sha:
        sys.exit(
            "published asset does not match the local file: %s != %s"
            % (sha256(fetched), local_sha)
        )
    print("verified: published sha256 == local sha256 (%d bytes)" % len(fetched))
    print("release url: %s" % release["html_url"])


if __name__ == "__main__":
    main()
