using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class SmsSenderAddress: FullAuditedEntity<Guid>, IMustHaveTenant
{
    [MaxLength(12)]
    public string Address { get; set; }
    [MaxLength(80)]
    public string Country { get; set; }
    [MaxLength(10)]
    public string CountryCode { get; set; }
    public int Status { get; set; } // SmsSenderIdStatus enum
    public int TenantId { get; set; }
}