"""Merge independent successful 67-type real GUI shards from one exact ELF.

Refuses missing/duplicate IDs, inconsistent source identity, malformed per-ID
results, partial shards and missing actual creation/recall/disk safety proof.
Produces no private fixture/reference material, only synthetic test ledger.
"""
import argparse
import hashlib
import json
from pathlib import Path
from live_all_window_catalog_acceptance import catalog_items


def merge(paths,expected_sha):
    expected={f'{code:08X}':(tab,index,name,kind,pool) for tab,index,name,code,kind,pool,_,_ in catalog_items()}
    merged={};shards=set();declared=None;batches=0
    for path in paths:
        result=json.loads((path/'result.json').read_text());ledger=json.loads((path/'catalog-ledger.json').read_text())
        assert result['sha256']==expected_sha and result['no_physical_output'] is True,path
        assert hashlib.sha256((path/'package/bin/gma2-port').read_bytes()).hexdigest()==expected_sha,path
        assert result['actual_manual_create']==result['actual_named_view_recall']==result['disk_typed_arrangements']==result['native_catalog_ids']==len(ledger),path
        if declared is None:declared=result['shards']
        assert result['shards']==declared and 0<=result['shard']<declared and result['shard'] not in shards,path
        shards.add(result['shard']);batches+=result['batches']
        wanted=list(expected)[len(expected)*result['shard']//declared:len(expected)*(result['shard']+1)//declared]
        assert [row['native_id'] for row in ledger]==wanted,path
        for row in ledger:
            raw=row['native_id']
            assert raw not in merged and raw in expected,raw
            assert (row['tab'],row['item'],row['manual_route'],row['window_type'],row['pool_kind'])==expected[raw],raw
            assert row['create'] is True and row['named_view_recall'] is True and isinstance(row['view'],str) and row['view'],raw
            merged[raw]=dict(row,verified_shard=result['shard'])
    assert declared and shards==set(range(declared)) and set(merged)==set(expected)
    return [merged[raw] for raw in expected],{'sha256':expected_sha,'native_catalog_ids':67,'actual_manual_create':67,'actual_named_view_recall':67,'disk_typed_arrangements':67,'batches':batches,'independent_shards':declared,'no_physical_output':True,'action_parity':'separate subsystem evidence; not claimed by this creation/recall test'}


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('output',type=Path);parser.add_argument('inputs',type=Path,nargs='+');parser.add_argument('--expected-sha',required=True);args=parser.parse_args()
    ledger,result=merge(args.inputs,args.expected_sha)
    args.output.mkdir(mode=0o700,parents=True,exist_ok=False)
    (args.output/'catalog-ledger.json').write_text(json.dumps(ledger,indent=2)+'\n')
    (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)


if __name__=='__main__':main()
