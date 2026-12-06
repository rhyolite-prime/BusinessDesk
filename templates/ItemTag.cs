using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class ItemTag: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    [MaxLength(200)]
    public string Name { get; set; }
    [MaxLength(150)]
    public string Description { get; set; }
    public int NumberOfTaggedProducts { get; set; }
    public int TenantId { get; set; }
}