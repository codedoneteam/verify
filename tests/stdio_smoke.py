#!/usr/bin/env python3
import json, os, subprocess, sys
requests = [
    '{invalid json',
    {'jsonrpc':'2.0','id':1,'method':'initialize','params':{'protocolVersion':'2025-11-25'}},
    {'jsonrpc':'2.0','method':'notifications/initialized'},
    {'jsonrpc':'2.0','id':2,'method':'tools/list'},
    {'jsonrpc':'2.0','id':3,'method':'tools/call','params':{'name':'review_answer','arguments':{'question':'','answer':'bad'}}},
    {'jsonrpc':'2.0','id':4,'method':'tools/call','params':{'name':'get_review','arguments':{'job_id':'invalid'}}},
    {'jsonrpc':'2.0','id':5,'method':'server/discover','params':{'_meta':{'io.modelcontextprotocol/protocolVersion':'2026-07-28'}}},
    {'jsonrpc':'2.0','id':6,'method':'ping'},
]
wire=''.join((r if isinstance(r,str) else json.dumps(r))+'\n' for r in requests)
p=subprocess.run([sys.argv[1]],input=wire,text=True,capture_output=True,env=dict(os.environ,ANTHROPIC_API_KEY='test-placeholder',OPENAI_API_KEY='test-placeholder'),timeout=10,check=True)
assert not p.stderr, p.stderr
r=[json.loads(line) for line in p.stdout.splitlines()]
assert len(r)==7 and r[0]['error']['code']==-32700
assert r[1]['result']['serverInfo']=={'name':'Verify','version':'3.1.0'}
assert [t['name'] for t in r[2]['result']['tools']]==['review_answer','get_review']
assert r[3]['result']['isError'] and r[4]['result']['isError']
assert r[5]['result']['resultType']=='complete' and r[6]['result']=={}
print('STDIO smoke test passed; no upstream requests')
