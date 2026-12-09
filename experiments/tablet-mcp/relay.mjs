import https from 'node:https';
import { readFileSync } from 'node:fs';
import { randomBytes } from 'node:crypto';
import express from 'express';
import { z } from 'zod';
import { McpServer } from '@modelcontextprotocol/sdk/server/mcp.js';
import { StreamableHTTPServerTransport } from '@modelcontextprotocol/sdk/server/streamableHttp.js';
import { mcpAuthRouter, getOAuthProtectedResourceMetadataUrl } from '@modelcontextprotocol/sdk/server/auth/router.js';
import { requireBearerAuth } from '@modelcontextprotocol/sdk/server/auth/middleware/bearerAuth.js';
import { InvalidGrantError, InvalidTokenError } from '@modelcontextprotocol/sdk/server/auth/errors.js';

const origin = new URL(process.env.RELAY_ORIGIN);
const resource = new URL('/mcp',origin);
const redirect = new URL(process.env.OAUTH_REDIRECT_URI);
if (origin.protocol !== 'https:') throw Error('Configure an HTTPS relay origin');
const client = {client_id:'toyfix', redirect_uris:[redirect.href], token_endpoint_auth_method:'none',
    grant_types:['authorization_code'], response_types:['code']};
const random = () => randomBytes(32).toString('hex');
const app = express();
app.disable('x-powered-by');
const devices = new Map(), forms = new Map(), grants = new Map(), tokens = new Map();
const ttl = 60 * 60 * 1000;
const scope = 'scene.edit';
const provider = {
    clientsStore:{getClient: id => id === client.client_id ? client : undefined},
    async authorize(client, params, res) {
        if (params.resource && params.resource.href !== resource.href) throw new InvalidGrantError('Unknown resource');
        if (forms.size >= 256) return res.sendStatus(429);
        const nonce = random();
        forms.set(nonce,{params, expires:Date.now()+300000});
        res.set({'Cache-Control':'no-store','Content-Security-Policy':"default-src 'none'; form-action 'self'; frame-ancestors 'none'"}).type('html').send(
            '<meta name="viewport" content="width=device-width, initial-scale=1"><title>Connect ToyFix</title><h1>Connect this ToyFix scene</h1><p>Allow ChatGPT to read and rename the selected object for this session. Disconnect anytime in the Project menu.</p>'+
            '<form method="post" action="/pair"><input type="hidden" name="nonce" value="'+nonce+'"><label>Code from ToyFix <input name="code" required autocomplete="off"></label> <button>Connect scene</button></form>');
    },
    async challengeForAuthorizationCode(client,code) {
        const grant=grants.get(code);
        if (!grant || grant.expires <= Date.now()) throw new InvalidGrantError('Expired code');
        return grant.params.codeChallenge;
    },
    async exchangeAuthorizationCode(client,code,verifier,redirectUri,audience) {
        const grant=grants.get(code);
        if (!grant || grant.expires<=Date.now() || redirectUri!==grant.params.redirectUri ||
            (audience && audience.href!==resource.href) || !devices.has(grant.device)) throw new InvalidGrantError('Invalid grant');
        grants.delete(code);
        const token=random();
        tokens.set(token,{device:grant.device,expires:Date.now()+ttl});
        return {access_token:token,token_type:'Bearer',expires_in:ttl/1000,scope};
    },
    async exchangeRefreshToken() {throw new InvalidGrantError('Pair the scene again');},
    async verifyAccessToken(token) {
        const access=tokens.get(token);
        if (!access || access.expires<=Date.now() || !devices.has(access.device)) throw new InvalidTokenError('Pair the scene again');
        return {token,clientId:client.client_id,scopes:[scope],resource,expiresAt:Math.floor(access.expires/1000)};
    }
};
app.use(mcpAuthRouter({provider,issuerUrl:origin,resourceServerUrl:resource,scopesSupported:[scope]}));
app.post('/pair',express.urlencoded({extended:false,limit:'1kb'}),(req,res)=>{
    const form=forms.get(req.body.nonce);
    forms.delete(req.body.nonce);
    const code=String(req.body.code).trim().toLowerCase();
    const found=[...devices].find(([,d])=> d.code===code && d.pairUntil>Date.now());
    if (!form || form.expires<=Date.now() || !found) return res.status(403).send('Pairing expired or code incorrect. Start again.');
    const [device,d]=found;
    d.code=null;
    const grant=random();
    grants.set(grant,{device,params:form.params,expires:Date.now()+60000});
    const url=new URL(form.params.redirectUri);
    url.searchParams.set('code',grant);
    if (form.params.state) url.searchParams.set('state',form.params.state);
    res.set('Cache-Control','no-store').redirect(303,url.href);
});
app.use(express.json({limit:'16kb'}));
function drop(key) {
    const d=devices.get(key);
    devices.delete(key);
    d?.wake?.();
    d?.job?.finish({error:'Tablet disconnected'});
}
app.use('/device',(req,res,next)=>{
    const key=(req.get('Authorization') || '').match(/^Bearer ([0-9a-f]{32})$/)?.[1];
    if (!key) return res.sendStatus(401);
    if (req.path==='/connect' && req.method==='POST') {
        if (devices.size>=64) return res.sendStatus(429);
        if (!/^[0-9a-f]{12}$/.test(req.body.code) || devices.has(key)) return res.sendStatus(400);
        devices.set(key,{code:req.body.code,pairUntil:Date.now()+300000,seen:Date.now(),expires:Date.now()+ttl});
        return res.json({});
    }
    const d=devices.get(key);
    if (!d) return res.sendStatus(401);
    req.device=d;
    req.deviceKey=key;
    d.seen=Date.now();
    next();
});
app.post('/device/disconnect',(req,res)=>{drop(req.deviceKey);res.json({});});
app.post('/device/poll',async (req,res)=>{
    const d=req.device;
    if (d.wake) return res.sendStatus(409);
    if (!d.job || d.job.sent) await new Promise(resolve=>{
        const timer=setTimeout(resolve,3000);
        d.wake=()=>{clearTimeout(timer);resolve();};
    });
    d.wake=null;
    if (!d.job || d.job.sent) return res.json({});
    d.job.sent=true;
    res.json(d.job.command);
});
app.post('/device/result',(req,res)=>{
    const job=req.device.job;
    if (!job || job.command.id!==req.body.id) return res.json({});
    job.finish(req.body);
    res.json({});
});
setInterval(()=>{
    const now=Date.now();
    for (const [k,d] of devices) if (now-d.seen>20000 || now>=d.expires) drop(k);
    for (const map of [forms,grants,tokens]) for (const [k,v] of map) if (v.expires<=now) map.delete(k);
},5000).unref();

app.post('/mcp',requireBearerAuth({verifier:provider,expectedResource:resource,resourceMetadataUrl:getOAuthProtectedResourceMetadataUrl(resource)}),async (req,res)=>{
    const d=devices.get(tokens.get(req.auth.token)?.device);
    if (!d) return res.sendStatus(401);
    const server=new McpServer({name:'toyfix',version:'0.1.0'});
    const call=async command=>{
        if (d.job) throw Error('The tablet is busy');
        const result=await new Promise(resolve=>{
            const timer=setTimeout(()=>d.job.finish({error:'Tablet response timed out. Read the selection before retrying.'}),9000);
            d.job={command:{...command,id:random()},sent:false,finish(value){clearTimeout(timer);d.job=null;resolve(value);}};
            d.wake?.();
        });
        return {isError:!!result.error,content:[{type:'text',text:result.error || JSON.stringify(result.result)}]};
    };
    server.registerTool('get_selection',{description:'Read the active object name in the paired ToyFix scene.',annotations:{readOnlyHint:true,openWorldHint:false}},()=>call({op:'selection'}));
    server.registerTool('rename_selection',{description:'Rename the single selected object if its name still matches expected. The edit is undoable and stays unsaved.',
        inputSchema:{expected:z.string().min(1).max(256),name:z.string().min(1).max(256)},annotations:{readOnlyHint:false,destructiveHint:false,openWorldHint:false}},args=>call({op:'rename',...args}));
    const transport=new StreamableHTTPServerTransport({sessionIdGenerator:undefined,enableJsonResponse:true});
    res.on('close',()=>server.close());
    await server.connect(transport);
    await transport.handleRequest(req,res,req.body);
});
https.createServer({key:readFileSync(process.env.TLS_KEY),cert:readFileSync(process.env.TLS_CERT)},app)
    .listen(Number(origin.port || 443),process.env.BIND_ADDRESS || '127.0.0.1');
