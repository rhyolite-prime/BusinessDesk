using System;
using System.ComponentModel.DataAnnotations.Schema;

namespace RhyolitePos.Models;

public class FlexConnectResponseHistory: Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid FlexConnectSetupId { get; set; }
    public string FlexConnectSetupName { get; set; }
    public bool IsSuccessful { get; set; }
    [Column(TypeName = "jsonb")] public string ServiceResponse { get; set; }
    
    public int TenantId { get; set; }
}