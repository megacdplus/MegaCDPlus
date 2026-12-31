-- Per-layer composite blend. One sample per CE. All delays below count
-- enabled pixels, not system clocks. No writes to the VDP render memories.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity md_blend is
  port (
    clk, pix_ce : in std_logic;
    blend_mode : in std_logic_vector(1 downto 0); -- 00 off, 01 smart, 10 smart + opaque, 11 all
    strong_pairs : in std_logic;
    soft : in std_logic_vector(2 downto 0) := "000"; -- registro $18: el programa pide fundir sus tramas (B, A, sprites)
    h40 : in std_logic;
    -- valid, SH, OBJ[6:0], B[6:0], Window, A[6:0]
    layers : in std_logic_vector(23 downto 0);
    hblank,vblank,hs,vs : in std_logic;
    red,green,blue : in std_logic_vector(7 downto 0);
    hblank_out,vblank_out,hs_out,vs_out : out std_logic;
    red_out,green_out,blue_out : out std_logic_vector(7 downto 0);
    mask_out : out std_logic_vector(2 downto 0)
  );
end entity;

architecture rtl of md_blend is
  subtype rgb is std_logic_vector(23 downto 0);
  subtype key is unsigned(3 downto 0);
  subtype rank_t is unsigned(2 downto 0);
  constant invalid : rank_t := "111";
  type sample is record
    c : rgb;
    sync : std_logic_vector(3 downto 0); -- HB VB HS VS
    owner : rank_t;
    win : std_logic;
    holes : std_logic_vector(2 downto 0);
    wide,low_planes : std_logic;
    addr : unsigned(8 downto 0);
    above : std_logic;
  end record;
  constant empty : sample := ((others=>'0'),"1100",invalid,'0',"000",'0','0',(others=>'0'),'0');
  type pipe_t is array(0 to 25) of sample;
  signal r : pipe_t := (others=>empty);
  signal xpos,prev_width : unsigned(8 downto 0) := (others=>'0');

  function edge(a,b : sample) return key is
    variable high, low : sample;
    variable open_bit : std_logic;
  begin
    if a.owner>b.owner then high:=a; low:=b; else high:=b; low:=a; end if;
    case to_integer(high.owner) is
      when 1|4 => open_bit:=low.holes(0);
      when 2|5 => open_bit:=low.holes(1);
      when 3|6 => open_bit:=low.holes(2);
      when others => open_bit:='0';
    end case;
    if a.owner/=b.owner and a.win=b.win and open_bit='1' then
      return high.win & high.owner;
    end if;
    return "0000";
  end function;

  function next_count(k,last : key; count,maximum : natural) return natural is
  begin
    if k=0 then return 0;
    elsif k/=last then return 1;
    elsif count<maximum then return count+1;
    else return count;
    end if;
  end function;

  signal eg,ep,eo,lg,lp,lo : key := (others=>'0');
  signal same2 : std_logic := '0';
  signal gc : natural range 0 to 7 := 0;
  signal pc : natural range 0 to 18 := 0;
  signal oc : natural range 0 to 9 := 0;
  -- Under a sprite, follow mutually exclusive A/B parities even when
  -- only one plane is populated. Phase is relative to the line origin.
  signal ew,lw : unsigned(1 downto 0) := "00";
  signal wc : natural range 0 to 11 := 0;
  signal aw : std_logic_vector(10 downto 0) := (others=>'0');
  signal wd : std_logic_vector(6 downto 0) := (others=>'0');
  signal weave : std_logic_vector(2 downto 0) := "000";
  signal opposite,even_tap : rgb := (others=>'0');
  signal distance,even_age : natural range 0 to 24 := 24;
  -- Single line. Read at stage 2, replace the same address at stage 3.
  type ram_t is array(0 to 511) of unsigned(17 downto 0);
  signal history : ram_t;
  signal previous,hit : unsigned(17 downto 0) := (others=>'0');
  signal ag : std_logic_vector(6 downto 0) := (others=>'0');
  signal ap : std_logic_vector(17 downto 0) := (others=>'0');
  signal ao : std_logic_vector(8 downto 0) := (others=>'0');
  -- An accepted window marks *links*, not just pixels. Delay its OR until
  -- the rightmost possible window including the link has been seen.
  signal gd : std_logic_vector(10 downto 0) := (others=>'0');
  signal od : std_logic_vector(8 downto 0) := (others=>'0');
  signal soft_on,eord : std_logic := '0';
  signal a4,a2 : std_logic_vector(8 downto 0) := (others=>'0');
  signal grid,pair,solid : std_logic_vector(2 downto 0) := (others=>'0');
  signal wall : std_logic := '0';
  signal cl,cc,cr : rgb := (others=>'0');
  type sums_t is array(0 to 2) of unsigned(8 downto 0);
  signal sides : sums_t := (others=>(others=>'0'));
  type weights_t is array(0 to 2) of unsigned(10 downto 0);
  signal weight : weights_t := (others=>(others=>'0'));
  signal half_d : std_logic := '0';
  signal tag,tag_d : std_logic_vector(2 downto 0) := "000";
begin
  process(clk)
    variable q : sample;
    variable a,b,s : boolean;
    variable ng,np,no,nw : natural;
    variable forward,reverse_phase : boolean;
    variable writeback : unsigned(17 downto 0);
    variable gl,gr : std_logic;
    variable depth : natural range 0 to 7;
    variable lft,rgt,open_soft : std_logic;
    variable kind : std_logic_vector(2 downto 0);
    variable left_c,right_c,result_c : rgb;
    variable total : unsigned(10 downto 0);
    variable center : unsigned(10 downto 0);
    variable sync_out : std_logic_vector(3 downto 0);
  begin
    if rising_edge(clk) and pix_ce='1' then
      if soft/="000" then soft_on<='1'; else soft_on<='0'; end if;
      -- Stage 0. Priority is indexed independently of palette colour.
      q:=empty;
      q.c:=red & green & blue;
      q.sync:=hblank & vblank & hs & vs;
      q.wide:=h40;
      q.addr:=xpos;
      if xpos<prev_width then q.above:='1'; end if;
      if vblank='1' then
        prev_width<=(others=>'0'); xpos<=(others=>'0');
      elsif hblank='1' then
        if xpos/=0 then prev_width<=xpos; end if;
        xpos<=(others=>'0');
      else
        xpos<=xpos+1;
      end if;
      a:=layers(3 downto 0)/="0000";
      b:=layers(11 downto 8)/="0000";
      s:=layers(18 downto 15)/="0000";
      q.win:=layers(7);
      if not ((a and layers(6)='1') or (b and layers(14)='1')) and layers(7)='0' then
        q.low_planes:='1';
      end if;
      if not b then q.holes(0):='1'; end if;
      if not a then q.holes(1):='1'; end if;
      if not s then q.holes(2):='1'; end if;
      if s and layers(21)='1' then q.owner:="110";
      elsif a and layers(6)='1' then q.owner:="101";
      elsif b and layers(14)='1' then q.owner:="100";
      elsif s then q.owner:="011";
      elsif a then q.owner:="010";
      elsif b then q.owner:="001";
      else q.owner:="000"; end if;
      if hblank='1' or vblank='1' or layers(23)='0' or
          (layers(22)='1' and layers(20 downto 16)="11111" and
           (q.owner=3 or q.owner=6)) then q.owner:=invalid; end if;
      r(0)<=q;
      r(1 to 25)<=r(0 to 24);

      -- Stage 1. Edge keys include Window so runs cannot cross into A.
      eg<=edge(r(0),r(1));
      ew<="00";
      forward:=r(1).holes(1)='0' or r(0).holes(0)='0';
      reverse_phase:=r(0).holes(1)='0' or r(1).holes(0)='0';
      if r(0).low_planes='1' and r(1).low_planes='1' and r(0).owner/=invalid
         and r(1).owner/=invalid and forward/=reverse_phase then
        if forward xor (r(0).addr(0)='1') then ew<="10"; else ew<="01"; end if;
      end if;
      if r(0).wide='1' then ep<=edge(r(0),r(2)); else ep<="0000"; end if;
      eo<="0000";
      if r(0).owner/=0 and r(0).owner/=invalid and r(0).owner=r(1).owner
         and r(0).win=r(1).win and r(0).c/=r(1).c then
        case to_integer(r(0).owner) is
          when 1|4 => open_soft:=soft(0);
          when 2|5 => open_soft:=soft(1);
          when others => open_soft:=soft(2);
        end case;
        if soft_on='0' or open_soft='1' then eo<=r(0).win & r(0).owner; end if;
      end if;
      if unsigned(r(0).c)>unsigned(r(1).c) then eord<='1'; else eord<='0'; end if;
      if r(0).c=r(2).c then same2<='1'; else same2<='0'; end if;

      -- Stage 2. Saturating run counters. 8/10/20 pixels = 7/9/18 links.
      ng:=next_count(eg,lg,gc,7);
      np:=next_count(ep,lp,pc,18);
      no:=next_count(eo,lo,oc,9);
      if same2='0' and eo/=0 then no:=1; end if;
      gc<=ng; pc<=np; oc<=no;
      lg<=eg; lp<=ep; lo<=eo;
      nw:=next_count(resize(ew,4),resize(lw,4),wc,11);
      lw<=ew; wc<=nw;
      hit<=(others=>'0');
      if nw=11 then hit(17 downto 16)<=ew; end if;
      if ng=7 then hit(3 downto 0)<=eg; end if;
      if soft_on='1' then
        -- trama corta: 13 = orden de los dos colores, 14 = cuatro enlaces
        if no>=2 then hit(7 downto 4)<=eo; hit(13)<=eord; end if;
        if no>=4 then hit(14)<='1'; end if;
      elsif no=9 then hit(7 downto 4)<=eo; end if;
      if np=18 then hit(11 downto 8)<=ep; end if;
      previous<=history(to_integer(r(1).addr));

      -- Stage 3. Depth counts adjacent rows, never intermittent hits.
      -- 3:0 grid, 7:4 opaque, 11:8 pairs, 12 pair depth >=2,
      -- 15:13 opaque depth (saturates at 5), 17:16 A/B phase.
      ag<=ag(5 downto 0) & '0';
      ao<=ao(7 downto 0) & '0';
      ap<=ap(16 downto 0) & '0';
      aw<=aw(9 downto 0) & '0';
      writeback:=hit;
      a4<=a4(7 downto 0) & (hit(14) and soft_on);
      a2<=a2(7 downto 0) & '0';
      if soft_on='1' and r(2).above='1' and hit(7 downto 4)/=0 and hit(7 downto 4)=previous(7 downto 4)
         and hit(13)/=previous(13) then a2(0)<='1'; end if;
      if hit(7 downto 4)/=0 and soft_on='0' then writeback(13):='1'; end if;
      if r(2).above='1' then
        if hit(3 downto 0)/=0 and hit(3 downto 0)=previous(3 downto 0) then ag(0)<='1'; end if;
        if hit(17 downto 16)/=0 and hit(17 downto 16)=previous(17 downto 16) then aw(0)<='1'; end if;
        if hit(11 downto 8)/=0 and hit(11 downto 8)=previous(11 downto 8) then
          writeback(12):='1'; ap(0)<=previous(12);
        end if;
        if soft_on='0' and hit(7 downto 4)/=0 and hit(7 downto 4)=previous(7 downto 4) then
          depth:=to_integer(previous(15 downto 13));
          if depth>=5 then ao(0)<='1'; depth:=5; else depth:=depth+1; end if;
          writeback(15 downto 13):=to_unsigned(depth,3);
        end if;
      end if;
      if r(2).sync(3 downto 2)="00" then
        history(to_integer(r(2).addr))<=writeback;
      end if;

      -- Stages 10/12/21. Align accepted links at 21. At 20 check
      -- whether an opaque end sample is really part of a solid wall.
      wd(6 downto 1)<=wd(5 downto 0);
      if unsigned(aw)/=0 then wd(0)<='1'; else wd(0)<='0'; end if;
      weave<=weave(1 downto 0) & wd(6);
      gd(10 downto 1)<=gd(9 downto 0);
      od(8 downto 1)<=od(7 downto 0);
      if unsigned(ag)/=0 then gd(0)<='1'; else gd(0)<='0'; end if;
      if unsigned(ao)/=0 or a4(8 downto 5)/="0000" or a2(8 downto 7)/="00" then od(0)<='1'; else od(0)<='0'; end if;
      wall<='0';
      if (r(20).owner>r(19).owner and r(21).owner=r(20).owner and r(21).c=r(20).c)
        or (r(19).owner>r(20).owner and r(18).owner=r(19).owner and r(18).c=r(19).c)
      then wall<='1'; end if;
      grid<=grid(1 downto 0) & (gd(10) and not wall);
      solid<=solid(1 downto 0) & od(8);
      pair(2 downto 1)<=pair(1 downto 0);
      if unsigned(ap)/=0 then pair(0)<='1'; else pair(0)<='0'; end if;

      -- Stage 24. Mirror the inside tap at a run boundary.
      left_c:=r(24).c; right_c:=r(22).c;
      lft:='0'; rgt:='0'; kind:="000";
      -- Cache the last visible background sample of either parity.
      -- Reset at every break. Never use a glyph as a colour tap.
      gl:=grid(2); gr:=grid(1);
      opposite<=even_tap; even_tap<=opposite;
      distance<=24; even_age<=24;
      if weave(2)='1' then
        if even_age<24 then distance<=even_age+1; end if;
        if distance<24 then even_age<=distance+1; end if;
      end if;
      if r(23).owner<=2 then
        opposite<=r(23).c; distance<=1;
        if weave(2)='1' and r(24).owner<=2 then gl:='1'; end if;
        if weave(1)='1' and r(22).owner<=2 then gr:='1'; end if;
      end if;
      if blend_mode="11" and r(23).owner/=invalid then
        if r(24).owner/=invalid then lft:='1'; end if;
        if r(22).owner/=invalid then rgt:='1'; end if;
        kind:="100";
      elsif blend_mode/="00" or soft_on='1' then
        if blend_mode/="00" and (gl='1' or gr='1') then
          lft:=gl; rgt:=gr; kind:="001";
        elsif blend_mode/="00" and weave(2 downto 1)="11" and r(23).owner<=2 and distance<=23 then
          left_c:=opposite; right_c:=opposite; lft:='1'; rgt:='1'; kind:="001";
        elsif blend_mode/="00" and (pair(2)='1' or pair(0)='1') then
          lft:=pair(2); rgt:=pair(0); kind:="010";
          left_c:=r(25).c; right_c:=r(21).c;
        elsif blend_mode="10" or soft_on='1' then
          lft:=solid(2); rgt:=solid(1); kind:="011";
        end if;
      end if;
      if lft='0' and rgt='0' then
        left_c:=r(23).c; right_c:=r(23).c; kind:="000";
      elsif lft='0' then left_c:=right_c;
      elsif rgt='0' then right_c:=left_c; end if;
      cl<=left_c; cr<=right_c; cc<=r(23).c; tag<=kind;

      -- Stage 25 computes the centre weight and rounding bias in
      -- parallel with the neighbours. Stage 26 needs only one adder.
      tag_d<=tag; half_d<='0';
      for i in 0 to 2 loop
        sides(i)<=resize(unsigned(cl(8*i+7 downto 8*i)),9)+unsigned(cr(8*i+7 downto 8*i));
        center:=resize(unsigned(cc(8*i+7 downto 8*i)),11);
        if tag="010" and strong_pairs='0' then
          weight(i)<=shift_left(center,1)+shift_left(center,2)+4;
          half_d<='1';
        else
          weight(i)<=shift_left(center,1)+2;
        end if;
        total:=resize(sides(i),11)+weight(i);
        if half_d='1' then
          result_c(8*i+7 downto 8*i):=std_logic_vector(total(10 downto 3));
        else
          result_c(8*i+7 downto 8*i):=std_logic_vector(total(9 downto 2));
        end if;
      end loop;
      sync_out:=r(25).sync;
      mask_out<=tag_d;
      -- Off retains the single CE register of cofi, including blanking.
      if blend_mode="00" and soft_on='0' then
        sync_out:=q.sync; result_c:=q.c; mask_out<="000";
      end if;
      hblank_out<=sync_out(3); vblank_out<=sync_out(2);
      hs_out<=sync_out(1); vs_out<=sync_out(0);
      red_out<=result_c(23 downto 16); green_out<=result_c(15 downto 8); blue_out<=result_c(7 downto 0);
    end if;
  end process;
end architecture;
