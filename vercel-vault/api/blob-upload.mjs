import { handleUpload } from "@vercel/blob/client";
import { verifyPasscode } from "../lib/auth.mjs";
import { readJsonBody, sendJson } from "../lib/http.mjs";
import { getStorageMode } from "../lib/store.mjs";

const SAFE_CLIENT_FILE_PATH = /^vault\/files\/[a-z0-9_-]{1,48}\/[a-zA-Z0-9][a-zA-Z0-9._-]{0,95}$/;

export default async function handler(req, res) {
  if (req.method !== "POST") return sendJson(res, 405, { error: "Method not allowed" });
  if (getStorageMode() !== "vercel-blob") {
    return sendJson(res, 503, { error: "Direct large-file Blob uploads require BLOB_READ_WRITE_TOKEN on Vercel." });
  }

  let body;
  try {
    body = await readJsonBody(req);
  } catch {
    return sendJson(res, 400, { error: "Invalid JSON body" });
  }

  let authStatus = 400;
  try {
    const jsonResponse = await handleUpload({
      body,
      request: req,
      onBeforeGenerateToken: async (pathname) => {
        const auth = await verifyPasscode(req);
        if (!auth.ok) {
          authStatus = auth.status;
          throw new Error(auth.error);
        }
        if (
          typeof pathname !== "string" ||
          pathname.includes("..") ||
          pathname.includes("\\") ||
          !SAFE_CLIENT_FILE_PATH.test(pathname)
        ) {
          authStatus = 400;
          throw new Error("Disallowed upload pathname");
        }
        return {
          maximumSizeInBytes: 250 * 1024 * 1024,
          addRandomSuffix: true,
          allowOverwrite: false,
        };
      },
      onUploadCompleted: async () => {
        // Metadata is committed explicitly via authenticated POST /api/commit
      },
    });
    return sendJson(res, 200, jsonResponse);
  } catch (err) {
    const msg = authStatus === 401 || authStatus === 503 ? err?.message : "Upload authorization failed";
    return sendJson(res, authStatus, { error: msg || "Upload authorization failed" });
  }
}
